#include "App.hpp"

#include "Console.hpp"
#include "Pages.hpp"
#include "Thumbnail.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <exception>
#include <format>
#include <numeric>
#include <print>
#include <ranges>
#include <span>
#include <thread>
#include <utility>

namespace tg {

namespace json = boost::json;

namespace {

// the most messages getChatHistory gives at once
constexpr std::size_t history_request_limit = 100;

std::vector<std::size_t> heights(const std::vector<PrintedMessage>& messages) {
	return messages | std::views::transform([](const PrintedMessage& message) { return message.rows.size(); }) |
		std::ranges::to<std::vector>();
}

std::size_t totalRows(const std::vector<PrintedMessage>& messages) {
	const auto rows = heights(messages);
	return std::reduce(rows.begin(), rows.end(), std::size_t{0});
}

PrintedMessage rowsPart(const PrintedMessage& message, std::size_t first_row, std::size_t end_row) {
	return {message.message, {message.rows.begin() + first_row, message.rows.begin() + end_row}};
}

template <class... F>
struct Overloaded : F... {
	using F::operator()...;
};

bool isError(const json::object& answer) { return typeOf(answer) == "error"; }

std::string_view errorText(const json::object& error) { return error.at("message").as_string(); }

struct Question {
	std::string_view prompt;
	std::string_view request;
	std::string_view field;
};
constexpr Question questions[] = {
	{"Phone number (e.g. +48123456789): ", "setAuthenticationPhoneNumber", "phone_number"},
	{"Code: ", "checkAuthenticationCode", "code"},
	{"Password: ", "checkAuthenticationPassword", "password"},
};

// "29.11 21:05" in the local time zone
std::string localTime(std::chrono::sys_seconds time) {
	return std::format("{:%d.%m %H:%M}", std::chrono::zoned_time{std::chrono::current_zone(), time});
}

}

App::App(Settings settings) :
	settings_{std::move(settings)},
	events_{std::make_shared<EventQueue<Event>>()},
	client_{[events = events_](json::object object) { events->push(TdObject{std::move(object)}); }} {}

void App::run() {
	// a blocked console read cannot be interrupted, so the thread is detached
	// and the process ends while it waits
	std::thread{[events = events_] {
		while (true) {
			auto input = console::readLineOrArrow();
			if (!input) {
				events->push(InputLine{std::nullopt});
				return;
			}
			if (const auto* arrow = std::get_if<console::Arrow>(&*input)) {
				events->push(*arrow);
			} else {
				events->push(InputLine{std::move(std::get<std::string>(*input))});
			}
		}
	}}.detach();

	// TDLib starts the client after its first request
	client_.send({{"@type", "getOption"}, {"name", "version"}});

	while (!closed_) {
		std::visit(Overloaded{
			[this](const TdObject& event) { onTdObject(event.object); },
			[this](const InputLine& event) { onLine(event); },
			[this](console::Arrow arrow) { onArrow(arrow); },
		}, events_->pop());
		if (usesPrompt() && !prompt_shown_) {
			console::showPrompt(note_);
			prompt_shown_ = true;
		}
		// a redirected output (a pipe, the CLion console) is fully buffered:
		// without this the answer to a command shows up only when the buffer is full
		std::fflush(stdout);
	}
	say("Closed.");
}

void App::onTdObject(const json::object& object) {
	if (client_.handleAnswer(object)) {
		return;
	}
	try {
		const std::string_view type = typeOf(object);
		if (type == "updateAuthorizationState") {
			onAuthorizationState(object.at("authorization_state").as_object());
			return;
		}
		chats_.apply(object);
		if (type == "updateNewMessage") {
			onNewMessage(object.at("message").as_object());
		} else if (type == "updateMessageSendFailed") {
			note("The message was not sent: {}", errorText(object.at("error").as_object()));
		}
	} catch (const std::exception& error) {
		std::println(stderr, "Cannot read a TDLib update: {}", error.what());
	}
}

void App::onAuthorizationState(const json::object& state) {
	const std::string_view type = typeOf(state);

	if (type == "authorizationStateWaitTdlibParameters") {
		client_.send(
			{
				{"@type", "setTdlibParameters"},
				{"use_test_dc", settings_.test_dc},
				{"database_directory", settings_.db_dir},
				{"use_message_database", true},
				{"use_secret_chats", false},
				{"api_id", settings_.api_id},
				{"api_hash", settings_.api_hash},
				// these must not be empty, otherwise TDLib rejects the request
				{"system_language_code", "en"},
				{"device_model", "Desktop"},
				{"application_version", "0.1"},
			},
			[this](const json::object& answer) {
				if (isError(answer)) {
					say("TDLib rejected the parameters: {}", errorText(answer));
					close();
				}
			});
	} else if (type == "authorizationStateWaitPhoneNumber") {
		say("Log in to Telegram (/quit exits).");
		ask(Ask::PhoneNumber);
	} else if (type == "authorizationStateWaitCode") {
		say("The login code was sent to your Telegram app or by SMS.");
		ask(Ask::Code);
	} else if (type == "authorizationStateWaitPassword") {
		say("The account has a 2FA password (hint: {}).", state.at("password_hint").as_string());
		ask(Ask::Password);
	} else if (type == "authorizationStateReady") {
		logged_in_ = true;
		ask_ = Ask::Nothing;
		say("Logged in. Type /help to see the commands.");
		loadChats();
	} else if (type == "authorizationStateLoggingOut") {
		say("Logging out...");
	} else if (type == "authorizationStateClosed") {
		closed_ = true;
	} else if (type != "authorizationStateClosing") {
		// registration, e-mail login, QR login: not supported by this client
		say("This login step ({}) is not supported, finish it in the official app.", type);
		close();
	}
}

void App::onLine(const InputLine& input) {
	if (!input.line) {
		close();
		return;
	}
	const std::string_view line = *input.line;

	if (!logged_in_) {
		if (trim(line) == "/quit") {
			close();
		} else {
			answerLogin(line);
		}
		return;
	}
	if (prompt_shown_) {
		console::eraseInput(line, note_);
		prompt_shown_ = false;
	}
	// a note answers the previous input
	note_.clear();
	if (trim(line).empty()) {
		return;
	}
	const auto parsed = parseCommand(line);
	if (!parsed) {
		note("{}", parsed.error());
		return;
	}
	std::visit([this](const auto& alternative) { run(alternative); }, *parsed);
}

void App::onArrow(console::Arrow arrow) {
	if (!logged_in_) {
		return;
	}
	if (!note_.empty()) {
		hidePrompt();
		note_.clear();
	}
	using enum console::Arrow;
	if (open_chat_ != 0 && arrow == Up) {
		run(command::Older{});
	} else if (open_chat_ != 0 && arrow == Down) {
		run(command::Newer{});
	} else if (chats_page_ != 0 && (arrow == Left || arrow == Right)) {
		const std::size_t pages = pageCount(chats_.privateChats().size(), settings_.chats_page_lines);
		if (arrow == Left && chats_page_ == 1) {
			note("(this is the first page)");
		} else if (arrow == Right && chats_page_ >= pages) {
			note("(this is the last page)");
		} else {
			run(command::ListChats{arrow == Right ? chats_page_ + 1 : chats_page_ - 1});
		}
	}
}

void App::answerLogin(std::string_view line) {
	// spaces can be a part of the password
	const std::string_view answer = ask_ == Ask::Password ? line : trim(line);
	if (ask_ == Ask::Nothing) {
		note("Please wait...");
		return;
	}
	if (answer.empty()) {
		ask(ask_);
		return;
	}

	const Question& question = questions[static_cast<int>(ask_) - 1];
	json::object request{{"@type", question.request}, {question.field, answer}};
	// a right answer brings the next authorization state,
	// a wrong one only an error for this request, then the same question is asked again
	const Ask asked = std::exchange(ask_, Ask::Nothing);
	client_.send(std::move(request), [this, asked](const json::object& answer) {
		if (isError(answer)) {
			say("Telegram: {}", errorText(answer));
			ask(asked);
		}
	});
}

void App::ask(Ask what) {
	ask_ = what;
	if (what != Ask::Nothing) {
		std::print("{}", questions[static_cast<int>(what) - 1].prompt);
		std::fflush(stdout);
	}
}

void App::run(const command::ListChats& list) {
	const auto chats = chats_.privateChats();
	if (chats.empty()) {
		note("No private chats (yet: they may still be loading).");
		return;
	}
	const std::size_t page_size = settings_.chats_page_lines - chats_frame_lines;
	const std::size_t pages = pageCount(chats.size(), page_size);
	if (list.page > pages) {
		note("There are {} pages of chats.", pages);
		return;
	}
	leaveChat();
	clearScreen();
	shown_chats_ = chats | std::views::transform([](const Chat* chat) { return chat->id; }) |
		std::ranges::to<std::vector>();

	const std::size_t first = (list.page - 1) * page_size;
	const auto page = (chats | std::views::chunk(page_size))[list.page - 1];
	for (const auto& [i, chat] : std::views::enumerate(page)) {
		const std::size_t n = first + static_cast<std::size_t>(i) + 1;
		if (chat->unread_count > 0) {
			say("{:3}. {} ({} unread)", n, chat->title, chat->unread_count);
		} else {
			say("{:3}. {}", n, chat->title);
		}
	}
	padTo(static_cast<std::size_t>(std::ranges::distance(page)), page_size);
	chats_page_ = list.page;
	if (pages > 1) {
		say("Page {}/{} (Left / Right or /chats N: other pages)", list.page, pages);
	} else {
		say("");
	}
}

void App::run(const command::OpenChat& open) {
	if (shown_chats_.empty()) {
		note("Type /chats first.");
		return;
	}
	if (open.n > shown_chats_.size()) {
		note("There is no chat {}, /chats shows {}.", open.n, shown_chats_.size());
		return;
	}
	open_chat_ = shown_chats_[open.n - 1];
	chats_page_ = 0;
	page_starts_ = {PageStart{}};
	showPage();
}

void App::run(const command::Older&) {
	if (!canTurnPage()) {
		return;
	}
	if (history_end_) {
		note("(no older messages)");
		return;
	}
	page_starts_.push_back(older_page_start_);
	showPage();
}

void App::run(const command::Newer&) {
	if (!canTurnPage()) {
		return;
	}
	if (page_starts_.size() == 1) {
		note("(these are the newest messages)");
		return;
	}
	page_starts_.pop_back();
	showPage();
}

bool App::canTurnPage() {
	if (open_chat_ == 0) {
		note("Open a chat first: /chats, then /open N.");
		return false;
	}
	// a second key press while the page is loading would skip a page
	return !loading_;
}

// the screen keeps the previous page until this one is loaded
void App::showPage() {
	loading_ = true;
	const PageStart& start = page_starts_.back();
	std::vector<PrintedMessage> loaded;
	if (start.cut) {
		loaded.push_back(*start.cut);
	}
	loadHistory(open_chat_, start.before, std::move(loaded));
}

void App::run(const command::Send& send) {
	if (open_chat_ == 0) {
		note("Open a chat first: /chats, then /open N.");
		return;
	}
	// the message is printed when it comes back as updateNewMessage
	client_.send(
		{
			{"@type", "sendMessage"},
			{"chat_id", open_chat_},
			{"input_message_content",
				{{"@type", "inputMessageText"}, {"text", {{"@type", "formattedText"}, {"text", send.text}}}}},
		},
		[this](const json::object& answer) {
			if (isError(answer)) {
				note("The message was not sent: {}", errorText(answer));
			}
		});
}

void App::run(const command::Help&) {
	leaveChat();
	chats_page_ = 0;
	clearScreen();
	std::print("{}", helpText());
}

void App::run(const command::Logout&) { client_.send({{"@type", "logOut"}}); }

void App::run(const command::Quit&) { close(); }

void App::loadChats() {
	// TDLib sends the chats as updateNewChat; the answer 404 means that all are loaded
	client_.send({{"@type", "loadChats"}, {"chat_list", {{"@type", "chatListMain"}}}, {"limit", 100}},
		[this](const json::object& answer) {
			if (!isError(answer)) {
				loadChats();
			} else if (answer.at("code").to_number<int>() != 404) {
				say("Cannot load the chats: {}", errorText(answer));
			}
		});
}

void App::loadHistory(std::int64_t chat_id, std::int64_t from_message_id, std::vector<PrintedMessage> loaded) {
	// every message takes at least one row, so this many fill the rest of the page and one more
	// shows whether the history goes on
	const std::size_t used = totalRows(loaded);
	const std::size_t wanted = used < historyRows() ? historyRows() - used + 1 : 1;
	client_.send(
		{
			{"@type", "getChatHistory"},
			{"chat_id", chat_id},
			{"from_message_id", from_message_id},
			{"offset", 0},
			{"limit", std::min(wanted, history_request_limit)},
		},
		[this, chat_id, loaded = std::move(loaded)](const json::object& answer) mutable {
			if (isError(answer)) {
				loading_ = false;
				say("Cannot load the messages: {}", errorText(answer));
				return;
			}
			const json::array& messages = answer.at("messages").as_array();
			for (const json::value& message : messages) {
				Message parsed = parseMessage(message.as_object());
				loadStickerSetTitle(parsed);
				loadRepliedMessage(parsed);
				loaded.push_back(render(std::move(parsed)));
			}
			if (!messages.empty() && !layoutPage(heights(loaded), historyRows()).full) {
				const std::int64_t oldest = loaded.back().message.id;
				loadHistory(chat_id, oldest, std::move(loaded));
				return;
			}
			// another chat may have been opened while the messages were loading
			if (chat_id != open_chat_) {
				return;
			}
			if (std::exchange(reload_history_, false)) {
				showPage();
				return;
			}
			loading_ = false;
			showHistory(loaded);
		});
}

void App::showHistory(const std::vector<PrintedMessage>& loaded) {
	// the loading stops when the page is full, so a page that is not full is the beginning of the chat
	const PageLayout layout = layoutPage(heights(loaded), historyRows());
	history_end_ = !layout.full;
	page_.clear();
	for (const Piece& piece : layout.pieces) {
		page_.push_back(rowsPart(loaded[piece.message], piece.first_row, piece.end_row));
	}

	older_page_start_ = {};
	if (!layout.pieces.empty() && layout.pieces.back().first_row > 0) {
		// the older page goes on from where the oldest message was cut
		const Piece& cut = layout.pieces.back();
		const PrintedMessage& message = loaded[cut.message];
		older_page_start_ = {message.message.id, rowsPart(message, 0, cut.first_row)};
	} else if (!page_.empty()) {
		const std::size_t repeated = repeatedMessages(heights(page_), settings_.history_overlap, historyRows());
		older_page_start_.before = page_[page_.size() - repeated - 1].message.id;
	}

	drawHistory();
	if (page_starts_.size() == 1 && !page_.empty()) {
		markRead(open_chat_, page_.front().message.id);
	}
}

void App::drawHistory() {
	clearScreen();
	const Chat* chat = chats_.find(open_chat_);
	const std::string_view title = chat != nullptr ? std::string_view{chat->title} : "?";
	const bool newest = page_starts_.size() == 1;
	if (newest) {
		say("--- {} ---", title);
	} else {
		say("--- {}, page {} (older messages) ---", title, page_starts_.size());
	}

	if (page_.empty()) {
		say("(no messages)");
	}
	for (const PrintedMessage& message : page_ | std::views::reverse) {
		for (const std::string& row : message.rows) {
			say("{}", row);
		}
	}
	padTo(std::max<std::size_t>(totalRows(page_), 1), historyRows());

	if (!history_end_ && newest) {
		say("(Up or /older: older messages)");
	} else if (!history_end_) {
		say("(Up or /older: older messages, Down or /newer: newer)");
	} else if (!newest) {
		say("(the beginning of the chat, Down or /newer: newer)");
	} else {
		say("");
	}
}

std::size_t App::historyRows() const { return settings_.history_page_lines - history_frame_lines; }

void App::padTo(std::size_t used, std::size_t rows) {
	// a redirected output has no screen to fill
	if (!console::isConsoleOutput()) {
		return;
	}
	for (std::size_t row = used; row < rows; ++row) {
		say("");
	}
}

void App::onNewMessage(const json::object& object) {
	const Message message = parseMessage(object);
	if (message.chat_id == open_chat_) {
		if (page_starts_.size() > 1) {
			note("(new message, Down or /newer to see it)");
			return;
		}
		// The newest page is loaded again, so it keeps its height and the oldest messages
		// that no longer fit move to the older page; a page being loaded may lack the message.
		if (loading_) {
			reload_history_ = true;
		} else {
			showPage();
		}
		return;
	}
	const Chat* chat = chats_.find(message.chat_id);
	if (chat != nullptr && chat->is_private && chats_.senderName(message) != "You") {
		note("(new message from {})", chat->title);
	}
}

void App::loadStickerSetTitle(const Message& message) {
	const std::int64_t set_id = message.sticker_set_id;
	if (set_id == 0 || !sticker_set_titles_.try_emplace(set_id).second) {
		return;
	}
	client_.send({{"@type", "getStickerSet"}, {"set_id", set_id}}, [this, set_id](const json::object& answer) {
		// without the title the sticker stays "[sticker 😂]", it is not asked again
		if (isError(answer)) {
			return;
		}
		sticker_set_titles_[set_id] = std::string{answer.at("title").as_string()};
		refreshPage(std::ranges::any_of(page_, [set_id](const PrintedMessage& shown) {
			return shown.message.sticker_set_id == set_id;
		}));
	});
}

void App::loadRepliedMessage(const Message& message) {
	if (message.reply_to_message_id == 0) {
		return;
	}
	const std::pair key{message.reply_to_chat_id, message.reply_to_message_id};
	if (!replied_messages_.try_emplace(key).second) {
		return;
	}
	client_.send({{"@type", "getRepliedMessage"}, {"chat_id", message.chat_id}, {"message_id", message.id}},
		[this, key](const json::object& answer) {
			RepliedMessage& replied = replied_messages_[key];
			if (isError(answer)) {
				// deleted or not accessible, it is not asked again
				replied.text = "(message unavailable)";
			} else {
				const Message original = parseMessage(answer);
				replied = {chats_.senderName(original), original.text};
			}
			refreshPage(std::ranges::any_of(page_, [&key](const PrintedMessage& shown) {
				return std::pair{shown.message.reply_to_chat_id, shown.message.reply_to_message_id} == key;
			}));
		});
}

void App::refreshPage(bool shown) {
	if (loading_) {
		reload_history_ = true;
	} else if (shown) {
		showPage();
	}
}

PrintedMessage App::render(Message message) const {
	if (message.sticker_set_id != 0) {
		const auto title = sticker_set_titles_.find(message.sticker_set_id);
		if (title != sticker_set_titles_.end()) {
			message.text = stickerText(message.sticker_emoji, title->second);
		}
	}
	// One column less than the console: after a row of the full width some consoles move
	// the cursor to the next row by themselves, and the line break would add an empty row.
	const std::size_t console_width = console::width();
	const std::size_t width = console_width > 1 ? console_width - 1 : console_width;
	const std::string header = std::format("[{}] {}: ", localTime(message.date), chats_.senderName(message));
	std::vector<std::string> rows = message.reply_to_message_id != 0 ? replyRows(header, message, width)
																	   : wrapText(header + message.text, width);
	// a preview is narrower than a usual console, so each of its lines is one row
	for (const std::string& line : previewLines(message)) {
		rows.push_back("  " + line);
	}
	return {std::move(message), std::move(rows)};
}

std::vector<std::string> App::replyRows(const std::string& header, const Message& message, std::size_t width) const {
	// the reply goes under the quote, unless the console is too narrow to have room for it there
	constexpr std::size_t min_text_width = 16;
	std::size_t indent = columns(header);
	if (width != 0 && indent + 2 + min_text_width > width) {
		indent = 0;
	}
	std::vector<std::string> rows{firstRow(header + "┌---- " + quotedLine(message), width)};
	const std::string padding(indent, ' ');
	const std::vector<std::string> text = wrapText(message.text, width != 0 ? width - indent - 2 : 0);
	for (const auto& [i, row] : std::views::enumerate(text)) {
		rows.push_back(padding + (i == 0 ? "└ " : "  ") + row);
	}
	return rows;
}

std::string App::quotedLine(const Message& message) const {
	const auto found = replied_messages_.find({message.reply_to_chat_id, message.reply_to_message_id});
	if (found == replied_messages_.end() || found->second.text.empty()) {
		return "…";
	}
	const RepliedMessage& replied = found->second;
	// the sender may have quoted only a part of the message
	const std::string_view text = message.reply_quote.empty() ? replied.text : message.reply_quote;
	if (replied.sender.empty()) {
		return std::string{text};
	}
	return std::format("{}: {}", replied.sender, text);
}

std::vector<std::string> App::previewLines(const Message& message) const {
	// colors in a redirected output would only be garbage escape sequences
	if (message.thumbnail.empty() || !console::isConsoleOutput()) {
		return {};
	}
	const auto image = decodeJpeg(message.thumbnail);
	if (!image) {
		return {};
	}
	return renderHalfBlocks(blur(*image, settings_.preview_blur), settings_.preview_columns, settings_.preview_rows);
}

void App::leaveChat() {
	open_chat_ = 0;
	page_starts_.clear();
	page_.clear();
	reload_history_ = false;
}

void App::clearScreen() {
	console::clearScreen();
	prompt_shown_ = false;
}

bool App::usesPrompt() const { return logged_in_ && !closing_ && console::isInteractive(); }

void App::hidePrompt() {
	if (prompt_shown_) {
		console::hidePrompt(note_);
		prompt_shown_ = false;
	}
}

void App::markRead(std::int64_t chat_id, std::int64_t message_id) {
	client_.send({
		{"@type", "viewMessages"},
		{"chat_id", chat_id},
		{"message_ids", json::array{message_id}},
		{"force_read", true},
	});
}

void App::close() {
	if (!closing_) {
		closing_ = true;
		client_.send({{"@type", "close"}});
	}
}

}
