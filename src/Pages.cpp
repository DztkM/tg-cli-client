#include "Pages.hpp"

#include <algorithm>
#include <ranges>
#include <utility>

namespace tg {

std::size_t pageCount(std::size_t items, std::size_t page_size) { return (items + page_size - 1) / page_size; }

namespace {

bool startsCharacter(char byte) { return (static_cast<unsigned char>(byte) & 0xC0) != 0x80; }

}

std::vector<std::string> wrapText(std::string_view text, std::size_t width) {
	std::vector<std::string> rows;
	for (const auto line : std::views::split(text, '\n')) {
		std::string row;
		std::size_t characters = 0;
		for (const char byte : line) {
			// UTF-8 continuation bytes are not separate characters, a row never ends inside one
			const bool starts_character = startsCharacter(byte);
			if (starts_character && width != 0 && characters == width) {
				rows.push_back(std::exchange(row, {}));
				characters = 0;
			}
			row += byte;
			characters += starts_character ? 1 : 0;
		}
		rows.push_back(std::move(row));
	}
	// an empty text has no lines to split, but still takes a row
	if (rows.empty()) {
		rows.emplace_back();
	}
	return rows;
}

std::size_t textRows(std::string_view text, std::size_t width) { return wrapText(text, width).size(); }

std::size_t columns(std::string_view text) { return static_cast<std::size_t>(std::ranges::count_if(text, startsCharacter)); }

std::string firstRow(std::string_view text, std::size_t width) {
	const std::vector<std::string> rows = wrapText(text, width);
	if (rows.size() == 1) {
		return rows.front();
	}
	// the "…" takes the place of the last character, unless the row is short and has room for it
	std::string row = rows.front();
	if (width != 0 && columns(row) == width) {
		row = wrapText(row, width - 1).front();
	}
	return row + "…";
}

PageLayout layoutPage(std::span<const std::size_t> rows, std::size_t page_rows) {
	PageLayout layout;
	std::size_t used = 0;
	for (const auto [i, height] : std::views::enumerate(rows)) {
		const std::size_t free = page_rows - used;
		if (height <= free) {
			layout.pieces.push_back({static_cast<std::size_t>(i), 0, height});
			used += height;
			continue;
		}
		if (height > page_rows && free > 0) {
			layout.pieces.push_back({static_cast<std::size_t>(i), height - free, height});
		}
		layout.full = true;
		break;
	}
	return layout;
}

std::size_t repeatedMessages(std::span<const std::size_t> rows, std::size_t overlap, std::size_t page_rows) {
	if (rows.empty()) {
		return 0;
	}
	const std::size_t limit = std::min(overlap, rows.size() - 1);
	std::size_t used = 0;
	std::size_t count = 0;
	for (const std::size_t height : rows | std::views::reverse) {
		if (count == limit || used + height > page_rows / 2) {
			break;
		}
		used += height;
		++count;
	}
	return count;
}

}
