#include "ChatList.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ranges>
#include <sstream>
#include <string>
#include <vector>

namespace {

namespace json = boost::json;

json::object fixture(std::string_view name) {
	std::ifstream in{std::filesystem::path{TG_FIXTURES_DIR} / (std::string{name} + ".json")};
	std::stringstream text;
	text << in.rdbuf();
	return json::parse(text.str()).as_object();
}

json::object fixtureFor(std::string_view name, std::int64_t chat_id) {
	auto update = fixture(name);
	update["chat_id"] = chat_id;
	return update;
}

json::object newPrivateChat(std::int64_t id) {
	auto update = fixture("updateNewChat_private");
	update["chat"].as_object()["id"] = id;
	return update;
}

json::object mainPosition(std::int64_t chat_id, std::string_view order) {
	auto update = fixtureFor("updateChatPosition_main", chat_id);
	update["position"].as_object()["order"] = order;
	return update;
}

std::vector<std::int64_t> listedIds(const tg::ChatList& chats) {
	return chats.privateChats() | std::views::transform([](const tg::Chat* chat) { return chat->id; }) |
		std::ranges::to<std::vector>();
}

constexpr std::int64_t private_id = 100000001;

TEST(ChatListTest, PrivateChatIsListedAfterItsMainPosition) {
	tg::ChatList chats;
	// updateNewChat comes with empty positions
	chats.apply(fixture("updateNewChat_private"));
	EXPECT_TRUE(chats.privateChats().empty());

	chats.apply(fixtureFor("updateChatPosition_main", private_id));
	ASSERT_EQ(listedIds(chats), std::vector<std::int64_t>{private_id});
	EXPECT_EQ(chats.find(private_id)->title, "title sample");
	EXPECT_EQ(chats.find(private_id)->order, 9221294784512000004);
}

TEST(ChatListTest, SortedFromGreatestOrderThenById) {
	tg::ChatList chats;
	for (const std::int64_t id : {1, 2, 3}) {
		chats.apply(newPrivateChat(id));
	}
	chats.apply(mainPosition(1, "5"));
	chats.apply(mainPosition(2, "9"));
	chats.apply(mainPosition(3, "5"));
	EXPECT_EQ(listedIds(chats), (std::vector<std::int64_t>{2, 3, 1}));

	chats.apply(mainPosition(1, "10"));
	EXPECT_EQ(listedIds(chats), (std::vector<std::int64_t>{1, 2, 3}));
}

TEST(ChatListTest, FolderPositionDoesNotChangeTheList) {
	tg::ChatList chats;
	chats.apply(fixture("updateNewChat_private"));
	chats.apply(mainPosition(private_id, "5"));
	chats.apply(fixtureFor("updateChatPosition_folder", private_id));
	EXPECT_EQ(chats.find(private_id)->order, 5);
}

TEST(ChatListTest, ChatLeavesTheMainList) {
	// TDLib says it in three ways; the last one was seen for a chat moved to the archive
	const std::vector<json::object> leaving{
		mainPosition(private_id, "0"),
		fixtureFor("updateChatRemovedFromList_main", private_id),
		fixtureFor("updateChatLastMessage_noPositions", private_id),
	};
	for (const auto& update : leaving) {
		SCOPED_TRACE(json::serialize(update.at("@type")));
		tg::ChatList chats;
		chats.apply(fixture("updateNewChat_private"));
		chats.apply(mainPosition(private_id, "5"));
		chats.apply(update);
		EXPECT_TRUE(chats.privateChats().empty());
		EXPECT_NE(chats.find(private_id), nullptr);
	}
}

TEST(ChatListTest, GroupsAreNotListed) {
	tg::ChatList chats;
	chats.apply(fixture("updateNewChat_supergroup"));
	chats.apply(fixture("updateChatPosition_main"));
	EXPECT_TRUE(chats.privateChats().empty());
}

TEST(ChatListTest, UpdatesOfUnknownChatAreIgnored) {
	tg::ChatList chats;
	chats.apply(fixture("updateChatPosition_main"));
	chats.apply(fixture("updateChatLastMessage_noPositions"));
	EXPECT_EQ(chats.find(-1003000000001), nullptr);
}

// --- messages ---

TEST(MessageTest, OtherContentIsShownByTypeWithCaption) {
	const auto history = fixture("getChatHistory_next");
	auto photo = history.at("messages").at(1).as_object();
	EXPECT_EQ(tg::parseMessage(photo).text, "[photo] sample text 3");

	photo["content"] = json::object{{"@type", "messageVoiceNote"}};
	EXPECT_EQ(tg::parseMessage(photo).text, "[voiceNote]");
}

TEST(MessageTest, StickerKeepsItsEmojiAndSet) {
	const auto message = tg::parseMessage(fixture("updateNewMessage_sticker").at("message").as_object());
	EXPECT_EQ(message.text, "[sticker 😂]");
	EXPECT_EQ(message.sticker_emoji, "😂");
	EXPECT_EQ(message.sticker_set_id, 5170233102089322753);
	EXPECT_TRUE(message.thumbnail.empty());
}

TEST(MessageTest, ReplyKeepsTheRepliedMessageAndQuote) {
	auto message = fixture("updateNewMessage_photo").at("message").as_object();
	EXPECT_EQ(tg::parseMessage(message).reply_to_message_id, 0);

	message["reply_to"] = json::object{
		{"@type", "messageReplyToMessage"},
		{"chat_id", 100000001},
		{"message_id", 1048576},
	};
	auto reply = tg::parseMessage(message);
	EXPECT_EQ(reply.reply_to_chat_id, 100000001);
	EXPECT_EQ(reply.reply_to_message_id, 1048576);
	EXPECT_TRUE(reply.reply_quote.empty());

	message["reply_to"].as_object()["quote"] = json::object{
		{"@type", "textQuote"},
		{"text", {{"@type", "formattedText"}, {"text", "в кино"}, {"entities", json::array{}}}},
		{"position", 0},
		{"is_manual", true},
	};
	EXPECT_EQ(tg::parseMessage(message).reply_quote, "в кино");
}

TEST(MessageTest, StickerText) {
	EXPECT_EQ(tg::stickerText("😂", "Funny Cats"), "[sticker 😂 · Funny Cats]");
	EXPECT_EQ(tg::stickerText("😂", ""), "[sticker 😂]");
	EXPECT_EQ(tg::stickerText("", "Funny Cats"), "[sticker · Funny Cats]");
	EXPECT_EQ(tg::stickerText("", ""), "[sticker]");
}

TEST(MessageTest, SenderName) {
	tg::ChatList chats;
	const auto message = tg::parseMessage(fixture("updateMessageSendSucceeded").at("message").as_object());
	EXPECT_EQ(chats.senderName(message), "user 100000002");

	auto user = fixture("updateUser");
	user["user"].as_object()["id"] = 100000002;
	chats.apply(user);
	EXPECT_EQ(chats.senderName(message), "first_name sample");

	chats.apply(json::object{
		{"@type", "updateOption"},
		{"name", "my_id"},
		{"value", {{"@type", "optionValueInteger"}, {"value", "100000002"}}},
	});
	EXPECT_EQ(chats.senderName(message), "You");
}

}
