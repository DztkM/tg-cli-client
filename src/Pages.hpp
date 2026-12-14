#pragma once

#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace tg {

std::size_t pageCount(std::size_t items, std::size_t page_size);

// Splits a UTF-8 text into console rows: at line breaks and after every `width` characters
// (0 = no wrapping, e.g. a redirected output). Every character is counted as one column,
// so a row with wide characters (CJK, some emoji) may still be wrapped by the console.
std::vector<std::string> wrapText(std::string_view text, std::size_t width);

std::size_t textRows(std::string_view text, std::size_t width);

// the characters of a UTF-8 text, each counted as one column like in wrapText
std::size_t columns(std::string_view text);

// The first row of the text cut to `width` columns, ending with "…" when something was cut
// (the rest of a longer text or the lines after a line break). Width 0 cuts only at a line break.
std::string firstRow(std::string_view text, std::size_t width);

// a part of a message on a page: its rows [first_row, end_row)
struct Piece {
	std::size_t message = 0;
	std::size_t first_row = 0;
	std::size_t end_row = 0;

	bool operator==(const Piece&) const = default;
};

struct PageLayout {
	// from the newest; `message` is an index into the heights given to layoutPage
	std::vector<Piece> pieces;
	// the page has no room for the rest of the messages, so they go to the older page
	bool full = false;
};

// Fills a page of page_rows from the bottom with messages of these heights, from the newest.
// A message that does not fit into the rest of the page goes to the older page as a whole,
// unless it is higher than any page: then its bottom rows fill the rest and the top rows
// stay for the older page.
PageLayout layoutPage(std::span<const std::size_t> rows, std::size_t page_rows);

// `rows` are the heights of the messages on a page, from the newest. Returns how many of the oldest
// ones the next (older) page shows again: at most `overlap`, in at most half of the page, so that
// a tall photo preview does not leave little room for the new messages, and never all of them,
// so the next page always moves on.
std::size_t repeatedMessages(std::span<const std::size_t> rows, std::size_t overlap, std::size_t page_rows);

}
