#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace tg {

struct Image {
	int width = 0;
	int height = 0;
	// RGB, row by row from the top
	std::vector<std::uint8_t> pixels;
};

// TDLib sends bytes (e.g. a minithumbnail) in JSON as base64
std::string decodeBase64(std::string_view text);

// std::nullopt when the bytes are not a readable JPEG
std::optional<Image> decodeJpeg(std::string_view bytes);

// Gaussian blur; sigma is in pixels, 0 leaves the image as it is.
// A minithumbnail is a JPEG of a few hundred bytes, so its 8x8 compression blocks are a large part
// of the picture; blurring hides their edges, as the official clients do.
Image blur(const Image& image, float sigma);

// The image as lines of "▀" with 24-bit color escape sequences: the text color paints
// the top half of a cell and the background the bottom half, so a cell holds two square pixels.
// The image keeps its proportions and fits into max_columns x max_rows cells.
std::vector<std::string> renderHalfBlocks(const Image& image, int max_columns, int max_rows);

}
