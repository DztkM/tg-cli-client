#include "ChatList.hpp"
#include "Thumbnail.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace {

namespace json = boost::json;

json::object photoMessage() {
	std::ifstream in{std::filesystem::path{TG_FIXTURES_DIR} / "updateNewMessage_photo.json"};
	std::stringstream text;
	text << in.rdbuf();
	return json::parse(text.str()).at("message").as_object();
}

// left half red, right half blue
tg::Image twoColors(int width, int height) {
	tg::Image image{width, height, {}};
	for (int y = 0; y < height; ++y) {
		for (int x = 0; x < width; ++x) {
			const bool red = x < width / 2;
			image.pixels.insert(image.pixels.end(), {std::uint8_t(red ? 255 : 0), 0, std::uint8_t(red ? 0 : 255)});
		}
	}
	return image;
}

constexpr std::string_view red_cell = "\x1b[38;2;255;0;0m\x1b[48;2;255;0;0m▀";
constexpr std::string_view blue_cell = "\x1b[38;2;0;0;255m\x1b[48;2;0;0;255m▀";

std::string repeat(std::string_view text, int times) {
	std::string result;
	for (int i = 0; i < times; ++i) {
		result += text;
	}
	return result;
}

TEST(ThumbnailTest, DecodesBase64WithPadding) {
	EXPECT_EQ(tg::decodeBase64("TWFu"), "Man");
	EXPECT_EQ(tg::decodeBase64("TWE="), "Ma");
	EXPECT_EQ(tg::decodeBase64("TQ=="), "M");
	EXPECT_EQ(tg::decodeBase64(""), "");
}

TEST(ThumbnailTest, PhotoMessageKeepsItsMinithumbnail) {
	const tg::Message message = tg::parseMessage(photoMessage());
	EXPECT_EQ(message.text, "[photo] sunset");

	const auto image = tg::decodeJpeg(message.thumbnail);
	ASSERT_TRUE(image.has_value());
	EXPECT_EQ(image->width, 16);
	EXPECT_EQ(image->height, 8);
	// JPEG is lossy, the colors are only close
	EXPECT_GT(image->pixels[0], 180);
	EXPECT_LT(image->pixels[2], 80);
}

TEST(ThumbnailTest, TextMessageHasNoThumbnail) {
	json::object message = photoMessage();
	message["content"] = json::parse(R"({"@type": "messageText", "text": {"@type": "formattedText", "text": "hi"}})");
	EXPECT_TRUE(tg::parseMessage(message).thumbnail.empty());
}

TEST(ThumbnailTest, BrokenJpegIsNotDecoded) { EXPECT_FALSE(tg::decodeJpeg("not a jpeg").has_value()); }

TEST(ThumbnailTest, RendersTwoPixelRowsPerLine) {
	// 8x4 pixels at 8 columns: 4 rows of pixels make 2 lines
	const auto lines = tg::renderHalfBlocks(twoColors(8, 4), 8, 10);
	ASSERT_EQ(lines.size(), 2u);
	const std::string expected = repeat(red_cell, 4) + repeat(blue_cell, 4) + "\x1b[0m";
	EXPECT_EQ(lines[0], expected);
	EXPECT_EQ(lines[1], expected);
}

TEST(ThumbnailTest, ShrinksByAveraging) {
	const auto lines = tg::renderHalfBlocks(twoColors(16, 8), 8, 10);
	ASSERT_EQ(lines.size(), 2u);
	EXPECT_EQ(lines[0], repeat(red_cell, 4) + repeat(blue_cell, 4) + "\x1b[0m");
}

TEST(ThumbnailTest, LandscapeFillsTheWidth) {
	EXPECT_EQ(tg::renderHalfBlocks(twoColors(8, 4), 4, 10).size(), 1u);
	EXPECT_EQ(tg::renderHalfBlocks(twoColors(8, 4), 16, 10).size(), 4u);
	EXPECT_EQ(tg::renderHalfBlocks(twoColors(40, 30), 40, 20).size(), 15u);
}

TEST(ThumbnailTest, PortraitFitsTheHeight) {
	const auto lines = tg::renderHalfBlocks(twoColors(26, 40), 40, 20);
	ASSERT_EQ(lines.size(), 20u);
	EXPECT_EQ(lines[0], repeat(red_cell, 13) + repeat(blue_cell, 13) + "\x1b[0m");
}

TEST(ThumbnailTest, EnlargingBlendsNeighbours) {
	// red | blue at 2 pixels -> 4: the middle pixels are 3/4 and 1/4 red
	const auto lines = tg::renderHalfBlocks(twoColors(2, 2), 4, 10);
	ASSERT_EQ(lines.size(), 2u);
	EXPECT_EQ(lines[0],
		std::string{red_cell} + "\x1b[38;2;191;0;64m\x1b[48;2;191;0;64m▀" + "\x1b[38;2;64;0;191m\x1b[48;2;64;0;191m▀" +
			std::string{blue_cell} + "\x1b[0m");
}

TEST(ThumbnailTest, BlurKeepsPlainColorsAndSoftensEdges) {
	const tg::Image image = twoColors(16, 2);
	EXPECT_EQ(tg::blur(image, 0).pixels, image.pixels);

	const tg::Image blurred = tg::blur(image, 1.2f);
	ASSERT_EQ(blurred.pixels.size(), image.pixels.size());
	// far from the edge the color stays, next to it red and blue mix
	EXPECT_EQ(blurred.pixels[0], 255);
	EXPECT_EQ(blurred.pixels[2], 0);
	const std::size_t near_edge = 7 * 3;
	EXPECT_LT(blurred.pixels[near_edge], 255);
	EXPECT_GT(blurred.pixels[near_edge + 2], 0);
	EXPECT_GT(blurred.pixels[near_edge], blurred.pixels[near_edge + 2]);
}

TEST(ThumbnailTest, NothingForZeroSizeOrEmptyImage) {
	EXPECT_TRUE(tg::renderHalfBlocks(twoColors(8, 4), 0, 10).empty());
	EXPECT_TRUE(tg::renderHalfBlocks(twoColors(8, 4), 10, 0).empty());
	EXPECT_TRUE(tg::renderHalfBlocks(tg::Image{}, 40, 20).empty());
}

}
