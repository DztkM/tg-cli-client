#pragma once

#include "ChatList.hpp"
#include "Console.hpp"
#include "Commands.hpp"
#include "EventQueue.hpp"
#include "TdClient.hpp"

#include <boost/json.hpp>

#include <cstdint>
#include <format>
#include <map>
#include <memory>
#include <optional>
#include <print>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

namespace tg {

struct Settings {
	std::int32_t api_id = 0;
	std::string api_hash;
	std::string db_dir;
	bool test_dc = false;
	// the size of photo previews in console cells (0 = no previews); 40 x 20 cells hold
	// 40 x 40 pixels, the most a minithumbnail has, so it is shown about pixel for pixel
	int preview_columns = 40;
	int preview_rows = 20;
	// Gaussian blur of the previews in pixels, 0 = none
	float preview_blur = 1.0f;
	// The console rows of a whole page, from its first line to the prompt, so that a page fills
	// the console window. The default fits the usual window of 30 rows.
	std::size_t chats_page_lines = 30;
	std::size_t history_page_lines = 30;
	// messages of a page shown again on the next older one, so the conversation is not cut
	std::size_t history_overlap = 1;
};

// The rows of a page that are not chats or messages: the page number or the title with the hint,
// then the note line, the empty line and the prompt. A page needs at least one more row.
inline constexpr std::size_t chats_frame_lines = 4;
inline constexpr std::size_t history_frame_lines = 5;

struct TdObject {
	boost::json::object object;
};
// a typed line; std::nullopt is the end of input (Ctrl+Z)
struct InputLine {
	std::optional<std::string> line;
};
using Event = std::variant<TdObject, InputLine, console::Arrow>;

// a message ready to print: its text wrapped to the console width, then its photo preview
struct PrintedMessage {
	Message message;
	std::vector<std::string> rows;
};

// The message a reply answers, both empty while it is loading. A deleted message has only a text.
struct RepliedMessage {
	std::string sender;
	std::string text;
};

// The bottom of a page of the open chat: the top rows of a message that the newer page cut off,
// then the messages older than `before` (0 = from the newest).
struct PageStart {
	std::int64_t before = 0;
	std::optional<PrintedMessage> cut;
};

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
	// Collects the messages older than from_message_id (0 = the newest) until the page is full
	// or the history ends; TDLib often answers with fewer than asked.
	void loadHistory(std::int64_t chat_id, std::int64_t from_message_id, std::vector<PrintedMessage> loaded);
	void showHistory(const std::vector<PrintedMessage>& loaded);
	// draws page_ padded with empty lines to the page height, so the prompt stays in one place
	void drawHistory();
	// the rows for the messages, without the frame of the page
	std::size_t historyRows() const;
	// empty lines from `used` rows to `rows`, so the prompt stays at the bottom of the page
	void padTo(std::size_t used, std::size_t rows);
	void onNewMessage(const boost::json::object& message);

	// asks TDLib for the title of the message's sticker set once; the page is drawn again when it comes
	void loadStickerSetTitle(const Message& message);
	// asks TDLib for the message a reply answers once, like loadStickerSetTitle
	void loadRepliedMessage(const Message& message);
	// The page is loaded again when it shows something that has just changed; a page being loaded
	// may have it already rendered the old way, so it is loaded again in any case.
	void refreshPage(bool shown);
	PrintedMessage render(Message message) const;
	// "[time] name: ┌---- sender: quoted message", then the text of the reply under "┌", after "└ "
	std::vector<std::string> replyRows(const std::string& header, const Message& message, std::size_t width) const;
	std::string quotedLine(const Message& message) const;
	std::vector<std::string> previewLines(const Message& message) const;
	void markRead(std::int64_t chat_id, std::int64_t message_id);
	void leaveChat();
	void clearScreen();
	// the prompt is drawn after the login, while the output is a console screen
	bool usesPrompt() const;
	// the main loop shows the prompt again after the event
	void hidePrompt();

	template <class... Args>
	void say(std::format_string<Args...> format, Args&&... args) {
		hidePrompt();
		std::println(format, std::forward<Args>(args)...);
	}

	// A short note or error. It goes to the line above the prompt, replacing the previous note,
	// so the page and the prompt do not move.
	template <class... Args>
	void note(std::format_string<Args...> format, Args&&... args) {
		// hidden with the old note, which tells how many rows to clear
		hidePrompt();
		note_ = std::format(format, std::forward<Args>(args)...);
		if (!usesPrompt()) {
			std::println("{}", note_);
		}
	}
	void close();

	Settings settings_;
	// shared with the detached console thread, which may outlive App
	std::shared_ptr<EventQueue<Event>> events_;
	TdClient client_;
	ChatList chats_;
	// sticker set id -> title; an empty title while it is loading or when it could not be loaded
	std::unordered_map<std::int64_t, std::string> sticker_set_titles_;
	// (chat id, message id) -> the message a reply answers
	std::map<std::pair<std::int64_t, std::int64_t>, RepliedMessage> replied_messages_;

	Ask ask_ = Ask::Nothing;
	bool logged_in_ = false;
	bool closed_ = false;
	bool closing_ = false;
	std::vector<std::int64_t> shown_chats_;
	// the note above the prompt, until the next input or a new screen
	std::string note_;
	bool prompt_shown_ = false;
	// What is on the screen, the arrows turn its pages: the page of /chats (0 = no list)
	// or the open chat (0 = none); at most one of them is set.
	std::size_t chats_page_ = 0;
	std::int64_t open_chat_ = 0;
	// the pages of the open chat turned so far, the last one is on the screen
	std::vector<PageStart> page_starts_;
	PageStart older_page_start_;
	// the messages on the screen, from the newest; the oldest and the newest may be only parts
	std::vector<PrintedMessage> page_;
	bool history_end_ = false;
	bool loading_ = false;
	// a new message came while the newest page was loading, the answer may lack it
	bool reload_history_ = false;
};

}
