#include "Thumbnail.hpp"

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#include <stb_image.h>

#include <algorithm>
#include <cmath>
#include <format>
#include <memory>

namespace tg {

namespace {

int base64Value(char c) {
	if (c >= 'A' && c <= 'Z') {
		return c - 'A';
	}
	if (c >= 'a' && c <= 'z') {
		return c - 'a' + 26;
	}
	if (c >= '0' && c <= '9') {
		return c - '0' + 52;
	}
	if (c == '+') {
		return 62;
	}
	if (c == '/') {
		return 63;
	}
	return -1;
}

// Each new pixel is the average of the source pixels under it.
Image shrink(const Image& image, int width, int height) {
	Image result{width, height, std::vector<std::uint8_t>(static_cast<std::size_t>(width * height * 3))};
	for (int y = 0; y < height; ++y) {
		const int top = y * image.height / height;
		const int bottom = std::max(top + 1, (y + 1) * image.height / height);
		for (int x = 0; x < width; ++x) {
			const int left = x * image.width / width;
			const int right = std::max(left + 1, (x + 1) * image.width / width);
			int sum[3] = {};
			for (int sy = top; sy < bottom; ++sy) {
				for (int sx = left; sx < right; ++sx) {
					const std::size_t from = static_cast<std::size_t>((sy * image.width + sx) * 3);
					for (int channel = 0; channel < 3; ++channel) {
						sum[channel] += image.pixels[from + channel];
					}
				}
			}
			const int count = (bottom - top) * (right - left);
			const std::size_t to = static_cast<std::size_t>((y * width + x) * 3);
			for (int channel = 0; channel < 3; ++channel) {
				result.pixels[to + channel] = static_cast<std::uint8_t>(sum[channel] / count);
			}
		}
	}
	return result;
}

// Each new pixel is mixed from the four nearest source pixels: repeating the pixels instead
// would turn a tiny image into uneven squares, as one pixel would take one or two cells.
Image enlarge(const Image& image, int width, int height) {
	Image result{width, height, std::vector<std::uint8_t>(static_cast<std::size_t>(width * height * 3))};
	const auto at = [&image](int x, int y, int channel) {
		return static_cast<float>(image.pixels[static_cast<std::size_t>((y * image.width + x) * 3 + channel)]);
	};
	for (int y = 0; y < height; ++y) {
		// the centers of the new pixels mapped onto the source
		const float sy = std::clamp((y + 0.5f) * image.height / height - 0.5f, 0.0f, image.height - 1.0f);
		const int y0 = static_cast<int>(sy);
		const int y1 = std::min(y0 + 1, image.height - 1);
		const float fy = sy - y0;
		for (int x = 0; x < width; ++x) {
			const float sx = std::clamp((x + 0.5f) * image.width / width - 0.5f, 0.0f, image.width - 1.0f);
			const int x0 = static_cast<int>(sx);
			const int x1 = std::min(x0 + 1, image.width - 1);
			const float fx = sx - x0;
			for (int channel = 0; channel < 3; ++channel) {
				const float top = at(x0, y0, channel) * (1 - fx) + at(x1, y0, channel) * fx;
				const float bottom = at(x0, y1, channel) * (1 - fx) + at(x1, y1, channel) * fx;
				result.pixels[static_cast<std::size_t>((y * width + x) * 3 + channel)] =
					static_cast<std::uint8_t>(std::lround(top * (1 - fy) + bottom * fy));
			}
		}
	}
	return result;
}

// One pass of a separable blur: along the rows (dx = 1) or the columns (dy = 1).
// The pixels beyond the border repeat the edge ones.
Image blurPass(const Image& image, const std::vector<float>& kernel, int dx, int dy) {
	Image result{image.width, image.height, std::vector<std::uint8_t>(image.pixels.size())};
	const int radius = static_cast<int>(kernel.size() / 2);
	for (int y = 0; y < image.height; ++y) {
		for (int x = 0; x < image.width; ++x) {
			float sum[3] = {};
			for (int i = -radius; i <= radius; ++i) {
				const int sx = std::clamp(x + i * dx, 0, image.width - 1);
				const int sy = std::clamp(y + i * dy, 0, image.height - 1);
				const std::size_t from = static_cast<std::size_t>((sy * image.width + sx) * 3);
				for (int channel = 0; channel < 3; ++channel) {
					sum[channel] += kernel[static_cast<std::size_t>(i + radius)] * image.pixels[from + channel];
				}
			}
			const std::size_t to = static_cast<std::size_t>((y * image.width + x) * 3);
			for (int channel = 0; channel < 3; ++channel) {
				result.pixels[to + channel] = static_cast<std::uint8_t>(std::lround(std::clamp(sum[channel], 0.0f, 255.0f)));
			}
		}
	}
	return result;
}

}

Image blur(const Image& image, float sigma) {
	if (sigma <= 0 || image.width <= 0 || image.height <= 0) {
		return image;
	}
	const int radius = static_cast<int>(std::ceil(3 * sigma));
	std::vector<float> kernel(static_cast<std::size_t>(2 * radius + 1));
	float total = 0;
	for (int i = -radius; i <= radius; ++i) {
		const float weight = std::exp(-(i * i) / (2 * sigma * sigma));
		kernel[static_cast<std::size_t>(i + radius)] = weight;
		total += weight;
	}
	for (float& weight : kernel) {
		weight /= total;
	}
	return blurPass(blurPass(image, kernel, 1, 0), kernel, 0, 1);
}

std::string decodeBase64(std::string_view text) {
	std::string bytes;
	bytes.reserve(text.size() * 3 / 4);
	unsigned buffer = 0;
	int bits = 0;
	for (char c : text) {
		const int value = base64Value(c);
		// "=" padding ends the data
		if (value < 0) {
			break;
		}
		buffer = (buffer << 6) | static_cast<unsigned>(value);
		bits += 6;
		if (bits >= 8) {
			bits -= 8;
			bytes.push_back(static_cast<char>((buffer >> bits) & 0xFF));
		}
	}
	return bytes;
}

std::optional<Image> decodeJpeg(std::string_view bytes) {
	int width = 0;
	int height = 0;
	int channels = 0;
	const std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> pixels{
		stbi_load_from_memory(reinterpret_cast<const stbi_uc*>(bytes.data()), static_cast<int>(bytes.size()), &width,
			&height, &channels, 3),
		stbi_image_free};
	if (!pixels) {
		return std::nullopt;
	}
	const std::size_t size = static_cast<std::size_t>(width * height * 3);
	return Image{width, height, std::vector<std::uint8_t>(pixels.get(), pixels.get() + size)};
}

std::vector<std::string> renderHalfBlocks(const Image& image, int max_columns, int max_rows) {
	if (max_columns <= 0 || max_rows <= 0 || image.width <= 0 || image.height <= 0) {
		return {};
	}
	// a console cell is about twice as tall as wide, so a half of it is a square pixel
	int columns = max_columns;
	int rows = std::max(1, (columns * image.height + image.width) / (2 * image.width));
	if (rows > max_rows) {
		rows = max_rows;
		columns = std::max(1, (rows * 2 * image.width + image.height / 2) / image.height);
	}
	const Image small = columns > image.width ? enlarge(image, columns, rows * 2) : shrink(image, columns, rows * 2);

	std::vector<std::string> lines;
	lines.reserve(static_cast<std::size_t>(rows));
	for (int row = 0; row < rows; ++row) {
		std::string line;
		for (int x = 0; x < columns; ++x) {
			const std::uint8_t* top = &small.pixels[static_cast<std::size_t>((row * 2 * columns + x) * 3)];
			const std::uint8_t* bottom = top + columns * 3;
			line += std::format("\x1b[38;2;{};{};{}m\x1b[48;2;{};{};{}m▀", top[0], top[1], top[2], bottom[0], bottom[1],
				bottom[2]);
		}
		line += "\x1b[0m";
		lines.push_back(std::move(line));
	}
	return lines;
}

}
