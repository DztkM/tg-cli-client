#include "Commands.hpp"

#include <charconv>
#include <optional>

namespace tg {

std::string_view trim(std::string_view text) {
	const auto first = text.find_first_not_of(" \t");
	if (first == std::string_view::npos) {
		return {};
	}
	return text.substr(first, text.find_last_not_of(" \t") - first + 1);
}

namespace {

// a number counted from 1, the whole text has to be the number
std::optional<std::size_t> positiveNumber(std::string_view text) {
	std::size_t number = 0;
	const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), number);
	if (text.empty() || error != std::errc{} || end != text.data() + text.size() || number == 0) {
		return std::nullopt;
	}
	return number;
}

}

std::expected<Command, std::string> parseCommand(std::string_view line) {
	line = trim(line);
	if (line.empty()) {
		return std::unexpected{"Empty line, type /help to see the commands."};
	}
	if (!line.starts_with('/')) {
		return command::Send{std::string{line}};
	}

	const auto space = line.find_first_of(" \t");
	const std::string_view name = line.substr(0, space);
	const std::string_view argument = space == std::string_view::npos ? "" : trim(line.substr(space));

	if (name == "/chats") {
		if (argument.empty()) {
			return command::ListChats{};
		}
		const auto page = positiveNumber(argument);
		if (!page) {
			return std::unexpected{"Usage: /chats or /chats PAGE, where PAGE is a number from 1."};
		}
		return command::ListChats{*page};
	}
	if (name == "/open") {
		const auto n = positiveNumber(argument);
		if (!n) {
			return std::unexpected{"Usage: /open N, where N is a number from /chats."};
		}
		return command::OpenChat{*n};
	}
	if (name == "/older") {
		return command::Older{};
	}
	if (name == "/newer") {
		return command::Newer{};
	}
	if (name == "/help") {
		return command::Help{};
	}
	if (name == "/logout") {
		return command::Logout{};
	}
	if (name == "/quit") {
		return command::Quit{};
	}
	return std::unexpected{"Unknown command " + std::string{name} + ", type /help to see the commands."};
}

std::string_view helpText() {
	return "Commands:\n"
		"  /chats [P]    list private chats, page P (20 on a page, the first by default;\n"
		"                Left / Right arrows on an empty line turn the pages)\n"
		"  /open N       open chat number N from /chats and show its last 20 messages\n"
		"  /older        20 older messages of the open chat (or the Up arrow on an empty line)\n"
		"  /newer        back to newer messages (or the Down arrow on an empty line)\n"
		"  text          any line without / is sent to the open chat\n"
		"  /help         this help\n"
		"  /logout       log out of the account and exit\n"
		"  /quit         exit, the login stays saved\n";
}

}
