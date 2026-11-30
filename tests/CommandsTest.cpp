#include "Commands.hpp"

#include <gtest/gtest.h>

namespace {

TEST(CommandsTest, CommandsWithoutArgument) {
	EXPECT_TRUE(std::holds_alternative<tg::command::ListChats>(*tg::parseCommand("/chats")));
	EXPECT_TRUE(std::holds_alternative<tg::command::Older>(*tg::parseCommand("/older")));
	EXPECT_TRUE(std::holds_alternative<tg::command::Newer>(*tg::parseCommand("/newer")));
	EXPECT_TRUE(std::holds_alternative<tg::command::Help>(*tg::parseCommand("/help")));
	EXPECT_TRUE(std::holds_alternative<tg::command::Logout>(*tg::parseCommand("/logout")));
	EXPECT_TRUE(std::holds_alternative<tg::command::Quit>(*tg::parseCommand("  /quit  ")));
}

TEST(CommandsTest, ChatsTakesOptionalPage) {
	EXPECT_EQ(std::get<tg::command::ListChats>(*tg::parseCommand("/chats")).page, 1u);
	EXPECT_EQ(std::get<tg::command::ListChats>(*tg::parseCommand("/chats 3")).page, 3u);
	for (const char* line : {"/chats 0", "/chats abc", "/chats 2x"}) {
		EXPECT_FALSE(tg::parseCommand(line).has_value()) << line;
	}
}

TEST(CommandsTest, OpenTakesNumber) {
	EXPECT_EQ(std::get<tg::command::OpenChat>(*tg::parseCommand("/open 3")).n, 3u);
	EXPECT_EQ(std::get<tg::command::OpenChat>(*tg::parseCommand(" /open   12 ")).n, 12u);
	for (const char* line : {"/open", "/open -1"}) {
		EXPECT_FALSE(tg::parseCommand(line).has_value()) << line;
	}
}

TEST(CommandsTest, TextWithoutSlashIsMessage) {
	EXPECT_EQ(std::get<tg::command::Send>(*tg::parseCommand("cześć, jak leci?")).text, "cześć, jak leci?");
	EXPECT_EQ(std::get<tg::command::Send>(*tg::parseCommand("  hello world ")).text, "hello world");
}

TEST(CommandsTest, EmptyLineIsError) {
	EXPECT_FALSE(tg::parseCommand("").has_value());
	EXPECT_FALSE(tg::parseCommand("   ").has_value());
}

TEST(CommandsTest, UnknownCommandIsError) {
	const auto command = tg::parseCommand("/foo bar");
	ASSERT_FALSE(command.has_value());
	EXPECT_NE(command.error().find("/foo"), std::string::npos) << command.error();
}

}
