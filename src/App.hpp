#pragma once

#include "ChatList.hpp"
#include "Console.hpp"
#include "Commands.hpp"
#include "EventQueue.hpp"
#include "TdClient.hpp"

#include <boost/json.hpp>

#include <cstdint>
#include <format>
#include <memory>
#include <optional>
#include <print>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace tg {

struct Settings {
	std::int32_t api_id = 0;
	std::string api_hash;
	std::string db_dir;
	bool test_dc = false;
};

struct TdObject {
	boost::json::object object;
};
// a typed line; std::nullopt is the end of input (Ctrl+Z)
struct InputLine {
	std::optional<std::string> line;
};
using Event = std::variant<TdObject, InputLine, console::Arrow>;

// The main loop: login, then the chat commands.
class App {
public:
	explicit App(Settings settings);

	// returns when TDLib is closed (/quit, /logout or the end of input)
	void run();

private:
	// what the login waits for from the user; the order matches the questions in App.cpp
	enum class Ask { Nothing, PhoneNumber, Code, Password };

	void onTdObject(const boost::json::object& object);
	void onAuthorizationState(const boost::json::object& state);
	void onLine(const InputLine& input);
	void onArrow(console::Arrow arrow);
	void answerLogin(std::string_view line);
	void ask(Ask what);

	void run(const command::ListChats&);
	void run(const command::OpenChat& open);
	void run(const command::Send& send);
	void run(const command::Older&);
	void run(const command::Newer&);
	void run(const command::Help&);
	void run(const command::Logout&);
	void run(const command::Quit&);

	void showPage();
	bool canTurnPage();
	void loadChats();
	// collects a page of messages older than from_message_id (0 = the newest);
	// TDLib often answers with fewer than asked, so it asks again
	void loadHistory(std::int64_t chat_id, std::int64_t from_message_id, std::vector<Message> loaded);
	void onNewMessage(const boost::json::object& message);
	void printMessage(const Message& message);
	void markRead(std::int64_t chat_id, std::int64_t message_id);
	void leaveChat();
	void clearScreen();

	template <class... Args>
	void say(std::format_string<Args...> format, Args&&... args) {
		std::println(format, std::forward<Args>(args)...);
		last_note_.clear();
	}

	// A short note or error. It replaces the previous note when nothing was printed after it,
	// so pressing an arrow at the last page many times does not fill the screen.
	template <class... Args>
	void note(std::format_string<Args...> format, Args&&... args) {
		if (!last_note_.empty()) {
			console::eraseInput(last_note_);
		}
		last_note_ = std::format(format, std::forward<Args>(args)...);
		std::println("{}", last_note_);
	}
	void close();

	Settings settings_;
	// shared with the detached console thread, which may outlive App
	std::shared_ptr<EventQueue<Event>> events_;
	TdClient client_;
	ChatList chats_;

	Ask ask_ = Ask::Nothing;
	bool logged_in_ = false;
	bool closed_ = false;
	bool closing_ = false;
	std::vector<std::int64_t> shown_chats_;
	std::string last_note_;
	// What is on the screen, the arrows turn its pages: the page of /chats (0 = no list)
	// or the open chat (0 = none); at most one of them is set.
	std::size_t chats_page_ = 0;
	std::int64_t open_chat_ = 0;
	// Pages of the open chat: each is loaded from the message id where it starts (0 = the newest).
	std::vector<std::int64_t> page_starts_;
	std::int64_t oldest_message_ = 0;
	bool history_end_ = false;
	bool loading_ = false;
};

}
