#include "ChatList.hpp"

#include "Thumbnail.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <functional>
#include <ranges>
#include <string_view>

namespace tg {

namespace json = boost::json;

std::string_view typeOf(const json::object& object) { return object.at("@type").as_string(); }

std::string stickerText(std::string_view emoji, std::string_view set_title) {
	std::string text = "[sticker";
	if (!emoji.empty()) {
		text += " " + std::string{emoji};
	}
	if (!set_title.empty()) {
		text += " · " + std::string{set_title};
	}
	return text + "]";
}

namespace {

std::int64_t idOf(const json::value& value) { return value.to_number<std::int64_t>(); }

// int64 values (the chat order, option values) come as strings
std::int64_t int64FromString(const json::value& value) {
	const std::string_view text = value.as_string();
	std::int64_t number = 0;
	std::from_chars(text.data(), text.data() + text.size(), number);
	return number;
}

// "messagePhoto" -> "[photo]", plus the caption when there is one
std::string describeContent(const json::object& content) {
	std::string_view type = typeOf(content);
	if (type == "messageText") {
		return std::string{content.at("text").at("text").as_string()};
	}
	if (type == "messageSticker") {
		return stickerText(content.at("sticker").at("emoji").as_string(), {});
	}
	std::string name{type.starts_with("message") ? type.substr(7) : type};
	if (!name.empty()) {
		name[0] = static_cast<char>(std::tolower(static_cast<unsigned char>(name[0])));
	}
	std::string text = "[" + name + "]";
	const json::value* caption = content.if_contains("caption");
	if (caption != nullptr && caption->is_object() && !caption->at("text").as_string().empty()) {
		text += " " + std::string{caption->at("text").as_string()};
	}
	return text;
}

// a photo, a video, a document and others keep the minithumbnail in their one nested object
std::string minithumbnailOf(const json::object& content) {
	for (const json::key_value_pair& field : content) {
		if (!field.value().is_object()) {
			continue;
		}
		const json::value* thumbnail = field.value().as_object().if_contains("minithumbnail");
		if (thumbnail != nullptr && thumbnail->is_object()) {
			return decodeBase64(thumbnail->at("data").as_string());
		}
	}
	return {};
}

}

Message parseMessage(const json::object& message) {
	const json::object& content = message.at("content").as_object();
	const json::value* sticker = typeOf(content) == "messageSticker" ? &content.at("sticker") : nullptr;
	Message result{
		.id = idOf(message.at("id")),
		.chat_id = idOf(message.at("chat_id")),
		.date = std::chrono::sys_seconds{std::chrono::seconds{idOf(message.at("date"))}},
		.text = describeContent(content),
		.thumbnail = minithumbnailOf(content),
		.sticker_emoji = sticker != nullptr ? std::string{sticker->at("emoji").as_string()} : std::string{},
		.sticker_set_id = sticker != nullptr ? int64FromString(sticker->at("set_id")) : 0,
	};
	const json::value& sender = message.at("sender_id");
	if (typeOf(sender.as_object()) == "messageSenderUser") {
		result.sender_user_id = idOf(sender.at("user_id"));
	} else {
		result.sender_chat_id = idOf(sender.at("chat_id"));
	}
	// replies to a story have another type and are shown as usual messages
	const json::value* reply_to = message.if_contains("reply_to");
	if (reply_to != nullptr && reply_to->is_object() && typeOf(reply_to->as_object()) == "messageReplyToMessage") {
		result.reply_to_chat_id = idOf(reply_to->at("chat_id"));
		result.reply_to_message_id = idOf(reply_to->at("message_id"));
		// TDLib leaves out an empty quote instead of sending null
		const json::value* quote = reply_to->as_object().if_contains("quote");
		if (quote != nullptr && quote->is_object()) {
			result.reply_quote = std::string{quote->at("text").at("text").as_string()};
		}
	}
	return result;
}

void ChatList::apply(const json::object& update) {
	const std::string_view type = typeOf(update);

	if (type == "updateNewChat") {
		const json::value& chat = update.at("chat");
		const std::int64_t id = idOf(chat.at("id"));
		chats_.insert_or_assign(id, Chat{
			.id = id,
			.title = std::string{chat.at("title").as_string()},
			.is_private = typeOf(chat.at("type").as_object()) == "chatTypePrivate",
			.unread_count = chat.at("unread_count").to_number<std::int32_t>(),
		});
		// always empty in practice, the positions come in the updates below
		setMainOrder(id, chat.at("positions").as_array());
		return;
	}
	if (type == "updateUser") {
		const json::value& user = update.at("user");
		std::string name{user.at("first_name").as_string()};
		const std::string_view last_name = user.at("last_name").as_string();
		if (!last_name.empty()) {
			name += " " + std::string{last_name};
		}
		user_names_.insert_or_assign(idOf(user.at("id")), std::move(name));
		return;
	}
	if (type == "updateOption") {
		if (update.at("name").as_string() == "my_id" && typeOf(update.at("value").as_object()) == "optionValueInteger") {
			my_id_ = int64FromString(update.at("value").at("value"));
		}
		return;
	}

	const json::value* chat_id = update.if_contains("chat_id");
	if (chat_id == nullptr) {
		return;
	}
	const auto found = chats_.find(idOf(*chat_id));
	if (found == chats_.end()) {
		return;
	}
	Chat& chat = found->second;

	if (type == "updateChatTitle") {
		chat.title = std::string{update.at("title").as_string()};
	} else if (type == "updateChatReadInbox") {
		chat.unread_count = update.at("unread_count").to_number<std::int32_t>();
	} else if (type == "updateChatPosition") {
		// folders and the archive have their own positions, only the main list is shown;
		// the order 0 takes the chat out of the list
		const json::value& position = update.at("position");
		if (typeOf(position.at("list").as_object()) == "chatListMain") {
			chat.order = int64FromString(position.at("order"));
		}
	} else if (type == "updateChatLastMessage" || type == "updateChatDraftMessage") {
		setMainOrder(chat.id, update.at("positions").as_array());
	} else if (type == "updateChatRemovedFromList") {
		if (typeOf(update.at("chat_list").as_object()) == "chatListMain") {
			chat.order = 0;
		}
	}
}

void ChatList::setMainOrder(std::int64_t chat_id, const json::array& positions) {
	const auto main = std::ranges::find_if(
		positions, [](const json::value& position) { return typeOf(position.at("list").as_object()) == "chatListMain"; });
	chats_.at(chat_id).order = main != positions.end() ? int64FromString(main->at("order")) : 0;
}

std::vector<const Chat*> ChatList::privateChats() const {
	auto chats = chats_ | std::views::values |
		std::views::filter([](const Chat& chat) { return chat.is_private && chat.order != 0; }) |
		std::views::transform([](const Chat& chat) { return &chat; }) | std::ranges::to<std::vector>();
	std::ranges::sort(chats, std::greater{}, [](const Chat* chat) { return ChatOrder{chat->order, chat->id}; });
	return chats;
}

const Chat* ChatList::find(std::int64_t chat_id) const {
	const auto found = chats_.find(chat_id);
	return found != chats_.end() ? &found->second : nullptr;
}

std::string ChatList::senderName(const Message& message) const {
	if (message.sender_user_id != 0) {
		if (message.sender_user_id == my_id_) {
			return "You";
		}
		const auto user = user_names_.find(message.sender_user_id);
		return user != user_names_.end() ? user->second : "user " + std::to_string(message.sender_user_id);
	}
	const Chat* chat = find(message.sender_chat_id);
	return chat != nullptr ? chat->title : "chat " + std::to_string(message.sender_chat_id);
}

}
