#pragma once

#include <cstddef>
#include <expected>
#include <string>
#include <string_view>
#include <variant>

namespace tg {

namespace command {
struct ListChats {
	std::size_t page = 1;
};
// n is the number shown by the last /chats, counted from 1
struct OpenChat {
	std::size_t n = 0;
};
struct Send {
	std::string text;
};
struct Older {};
struct Newer {};
struct Help {};
struct Logout {};
struct Quit {};
}

using Command = std::variant<command::ListChats, command::OpenChat, command::Send, command::Older,
	command::Newer, command::Help, command::Logout, command::Quit>;

// Parses a line typed after the login. A line without "/" is a message for the open chat.
// An unknown command or a wrong argument gives the text of the error.
std::expected<Command, std::string> parseCommand(std::string_view line);

std::string_view helpText();

std::string_view trim(std::string_view text);

}
