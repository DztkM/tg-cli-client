#pragma once

#include <boost/json.hpp>

#include <chrono>
#include <compare>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace tg {

struct Chat {
	std::int64_t id = 0;
	std::string title;
	bool is_private = false;
	// the place in the main chat list (TDLib sends it as a string), 0 = not in the main list
	std::int64_t order = 0;
	std::int32_t unread_count = 0;
};

struct ChatOrder {
	std::int64_t order = 0;
	std::int64_t id = 0;

	auto operator<=>(const ChatOrder&) const = default;
};

struct Message {
	std::int64_t id = 0;
	std::int64_t chat_id = 0;
	std::int64_t sender_user_id = 0;
	std::int64_t sender_chat_id = 0;
	std::chrono::sys_seconds date{};
	// the text of a text message; other content is shown as "[photo] caption" or "[sticker 😂]"
	std::string text;
	// JPEG bytes of a tiny blurred preview (photos, videos, documents...), empty when there is none
	std::string thumbnail;
	// a sticker's emoji and set (0 = no set); the set title is loaded separately, see stickerText
	std::string sticker_emoji;
	std::int64_t sticker_set_id = 0;
	// the message this one answers (0 = not a reply) and the part of it the sender quoted, if any
	std::int64_t reply_to_chat_id = 0;
	std::int64_t reply_to_message_id = 0;
	// set after the designated initializers in parseMessage, {} keeps them quiet about it
	std::string reply_quote{};
};

std::string_view typeOf(const boost::json::object& object);

// "[sticker 😂 · Funny Cats]", or "[sticker 😂]" while the set title is not known
std::string stickerText(std::string_view emoji, std::string_view set_title);

Message parseMessage(const boost::json::object& message);

// Chats and users known from TDLib updates. TDLib sends the whole chat list as updates
// after loadChats, the client only keeps it and answers questions about it.
class ChatList {
public:
	void apply(const boost::json::object& update);

	// private chats from the main list, from the top;
	// the pointers are valid until the next apply
	std::vector<const Chat*> privateChats() const;

	// nullptr when the chat is not known
	const Chat* find(std::int64_t chat_id) const;

	// "You" for our own messages, otherwise the name of the user or the title of the chat
	std::string senderName(const Message& message) const;

private:
	void setMainOrder(std::int64_t chat_id, const boost::json::array& positions);

	std::unordered_map<std::int64_t, Chat> chats_;
	std::unordered_map<std::int64_t, std::string> user_names_;
	std::int64_t my_id_ = 0;
};

}
