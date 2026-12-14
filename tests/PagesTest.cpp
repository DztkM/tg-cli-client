#include "Pages.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <string>
#include <vector>

namespace {

using Rows = std::vector<std::size_t>;

TEST(PagesTest, PageCountRoundsUp) {
	EXPECT_EQ(tg::pageCount(0, 20), 0u);
	EXPECT_EQ(tg::pageCount(20, 20), 1u);
	EXPECT_EQ(tg::pageCount(21, 20), 2u);
}

TEST(PagesTest, TextRowsCountLineBreaksAndWrapping) {
	EXPECT_EQ(tg::textRows("", 80), 1u);
	EXPECT_EQ(tg::textRows("one\ntwo", 80), 2u);
	EXPECT_EQ(tg::textRows("abcdefghij", 4), 3u);
	// "ąę" is four bytes but two characters
	EXPECT_EQ(tg::textRows("ąę", 2), 1u);
	// a redirected output does not wrap
	EXPECT_EQ(tg::textRows("abcdefghij\nx", 0), 2u);
}

TEST(PagesTest, WrapTextSplitsRowsByCharacters) {
	EXPECT_EQ(tg::wrapText("abcdefghij", 4), (std::vector<std::string>{"abcd", "efgh", "ij"}));
	EXPECT_EQ(tg::wrapText("ąęść\nx", 2), (std::vector<std::string>{"ąę", "ść", "x"}));
	EXPECT_EQ(tg::wrapText("", 10), (std::vector<std::string>{""}));
	EXPECT_EQ(tg::wrapText("abcdef", 0), (std::vector<std::string>{"abcdef"}));
}

using Pieces = std::vector<tg::Piece>;

TEST(PagesTest, ColumnsCountCharacters) {
	EXPECT_EQ(tg::columns(""), 0u);
	EXPECT_EQ(tg::columns("abc"), 3u);
	EXPECT_EQ(tg::columns("кино"), 4u);
}

TEST(PagesTest, FirstRowCutsLongText) {
	EXPECT_EQ(tg::firstRow("short", 10), "short");
	EXPECT_EQ(tg::firstRow("идём завтра в кино?", 8), "идём за…");
	EXPECT_EQ(tg::firstRow("one\ntwo", 10), "one…");
	EXPECT_EQ(tg::firstRow("long text\nmore", 0), "long text…");
}

TEST(PagesTest, WholeMessagesFillThePage) {
	const auto layout = tg::layoutPage(Rows{1, 1, 1, 1}, 3);
	EXPECT_EQ(layout.pieces, (Pieces{{0, 0, 1}, {1, 0, 1}, {2, 0, 1}}));
	EXPECT_TRUE(layout.full);
}

TEST(PagesTest, MessageThatFitsAPageMovesToTheOlderPage) {
	// a photo of 21 rows does not fit after 30 rows of text, but fits an empty page
	const auto layout = tg::layoutPage(Rows{10, 20, 21, 1}, 40);
	EXPECT_EQ(layout.pieces, (Pieces{{0, 0, 10}, {1, 0, 20}}));
	EXPECT_TRUE(layout.full);
}

TEST(PagesTest, PageNotFullIsTheEndOfHistory) {
	EXPECT_FALSE(tg::layoutPage(Rows{1, 2}, 40).full);
	// exactly full: the next message is needed to tell whether there is more
	EXPECT_FALSE(tg::layoutPage(Rows{2, 3}, 5).full);
	EXPECT_TRUE(tg::layoutPage(Rows{2, 3, 1}, 5).full);
	EXPECT_FALSE(tg::layoutPage(Rows{}, 10).full);
}

TEST(PagesTest, MessageHigherThanAPageIsCut) {
	// 3 rows are free under the newest message, the long one shows its last 3 rows there
	const auto layout = tg::layoutPage(Rows{2, 25, 1}, 5);
	EXPECT_EQ(layout.pieces, (Pieces{{0, 0, 2}, {1, 22, 25}}));
	EXPECT_TRUE(layout.full);

	// alone on a page it shows its bottom page_rows rows
	EXPECT_EQ(tg::layoutPage(Rows{22}, 5).pieces, (Pieces{{0, 17, 22}}));
}

TEST(PagesTest, MessageHigherThanAPageWaitsWhenThePageIsFull) {
	const auto layout = tg::layoutPage(Rows{5, 25}, 5);
	EXPECT_EQ(layout.pieces, (Pieces{{0, 0, 5}}));
	EXPECT_TRUE(layout.full);
}

TEST(PagesTest, RepeatedMessagesAreTheOldest) {
	EXPECT_EQ(tg::repeatedMessages(Rows{1, 1, 1, 1}, 2, 40), 2u);
	EXPECT_EQ(tg::repeatedMessages(Rows{1, 1, 1, 1}, 0, 40), 0u);
}

TEST(PagesTest, RepeatedMessagesTakeAtMostHalfOfThePage) {
	// the oldest message is a photo of 21 rows, more than half of 40
	EXPECT_EQ(tg::repeatedMessages(Rows{1, 1, 21}, 1, 40), 0u);
	EXPECT_EQ(tg::repeatedMessages(Rows{1, 15, 5}, 3, 40), 2u);
}

TEST(PagesTest, NextPageAlwaysMovesOn) {
	EXPECT_EQ(tg::repeatedMessages(Rows{1, 1}, 5, 40), 1u);
	EXPECT_EQ(tg::repeatedMessages(Rows{1}, 5, 40), 0u);
	EXPECT_EQ(tg::repeatedMessages(Rows{}, 5, 40), 0u);
}

}
