#include "App.hpp"

#include "Console.hpp"

#include <chrono>
#include <cstdio>
#include <exception>
#include <format>
#include <print>
#include <ranges>
#include <thread>
#include <utility>

namespace tg {

namespace json = boost::json;

namespace {

constexpr std::size_t page_size = 20;

std::size_t pageCount(std::size_t items) { return (items + page_size - 1) / page_size; }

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
	if (trim(line).empty()) {
		console::eraseInput(line);
		return;
	}
	console::eraseInput(line);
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
	using enum console::Arrow;
	if (open_chat_ != 0 && arrow == Up) {
		run(command::Older{});
	} else if (open_chat_ != 0 && arrow == Down) {
		run(command::Newer{});
	} else if (chats_page_ != 0 && (arrow == Left || arrow == Right)) {
		const std::size_t pages = pageCount(chats_.privateChats().size());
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
	const std::size_t pages = pageCount(chats.size());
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
	chats_page_ = list.page;
	if (pages > 1) {
		say("Page {}/{} (Left / Right or /chats N: other pages)", list.page, pages);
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
	page_starts_ = {0};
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
	page_starts_.push_back(oldest_message_);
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

void App::showPage() {
	clearScreen();
	const Chat* chat = chats_.find(open_chat_);
	const std::string_view title = chat != nullptr ? std::string_view{chat->title} : "?";
	if (page_starts_.size() == 1) {
		say("--- {} ---", title);
	} else {
		say("--- {}, page {} (older messages) ---", title, page_starts_.size());
	}
	loading_ = true;
	loadHistory(open_chat_, page_starts_.back(), {});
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

void App::loadHistory(std::int64_t chat_id, std::int64_t from_message_id, std::vector<Message> loaded) {
	client_.send(
		{
			{"@type", "getChatHistory"},
			{"chat_id", chat_id},
			{"from_message_id", from_message_id},
			{"offset", 0},
			{"limit", page_size - loaded.size()},
		},
		[this, chat_id, loaded = std::move(loaded)](const json::object& answer) mutable {
			if (isError(answer)) {
				loading_ = false;
				say("Cannot load the messages: {}", errorText(answer));
				return;
			}
			const json::array& messages = answer.at("messages").as_array();
			for (const json::value& message : messages) {
				loaded.push_back(parseMessage(message.as_object()));
			}
			if (!messages.empty() && loaded.size() < page_size) {
				const std::int64_t oldest = loaded.back().id;
				loadHistory(chat_id, oldest, std::move(loaded));
				return;
			}
			// another chat may have been opened while the messages were loading
			if (chat_id != open_chat_) {
				return;
			}
			loading_ = false;
			history_end_ = loaded.size() < page_size;
			if (loaded.empty()) {
				say("(no messages)");
				return;
			}
			oldest_message_ = loaded.back().id;
			for (const Message& message : loaded | std::views::reverse) {
				printMessage(message);
			}

			const bool newest = page_starts_.size() == 1;
			if (!history_end_ && newest) {
				say("(Up or /older: older messages)");
			} else if (!history_end_) {
				say("(Up or /older: older messages, Down or /newer: newer)");
			} else if (!newest) {
				say("(the beginning of the chat, Down or /newer: newer)");
			}
			if (newest) {
				markRead(chat_id, loaded.front().id);
			}
		});
}

void App::onNewMessage(const json::object& object) {
	const Message message = parseMessage(object);
	if (message.chat_id == open_chat_) {
		if (page_starts_.size() > 1) {
			note("(new message, Down or /newer to see it)");
			return;
		}
		printMessage(message);
		markRead(message.chat_id, message.id);
		return;
	}
	const Chat* chat = chats_.find(message.chat_id);
	if (chat != nullptr && chat->is_private && chats_.senderName(message) != "You") {
		note("(new message from {})", chat->title);
	}
}

void App::printMessage(const Message& message) {
	say("[{}] {}: {}", localTime(message.date), chats_.senderName(message), message.text);
}

void App::leaveChat() {
	open_chat_ = 0;
	page_starts_.clear();
}

void App::clearScreen() {
	console::clearScreen();
	last_note_.clear();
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
