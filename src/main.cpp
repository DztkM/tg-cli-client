// tg_client: a console Telegram client on TDLib.
#include "App.hpp"
#include "Console.hpp"

#include <boost/json.hpp>
#include <boost/program_options.hpp>

#include <charconv>
#include <cstdlib>
#include <expected>
#include <filesystem>
#include <format>
#include <fstream>
#include <iostream>
#include <print>
#include <sstream>
#include <string>
#include <string_view>

namespace json = boost::json;
namespace po = boost::program_options;

namespace {

struct Credentials {
	std::int32_t api_id = 0;
	std::string api_hash;
};

std::expected<Credentials, std::string> checkCredentials(std::string_view id_text, std::string_view hash) {
	Credentials credentials{.api_hash = std::string{hash}};
	const auto [end, error] = std::from_chars(id_text.data(), id_text.data() + id_text.size(), credentials.api_id);
	if (error != std::errc{} || end != id_text.data() + id_text.size() || credentials.api_id <= 0) {
		return std::unexpected{"api_id must be a positive number"};
	}
	if (hash.size() != 32 || hash.find_first_not_of("0123456789abcdefABCDEF") != std::string_view::npos) {
		return std::unexpected{"api_hash must have 32 hexadecimal characters"};
	}
	return credentials;
}

// From TG_API_ID and TG_API_HASH, otherwise from <db-dir>/api.json,
// otherwise the user is asked once and the answer is saved to that file.
std::expected<Credentials, std::string> obtainCredentials(const std::filesystem::path& db_dir) {
	const char* env_id = std::getenv("TG_API_ID");
	const char* env_hash = std::getenv("TG_API_HASH");
	if (env_id != nullptr && env_hash != nullptr) {
		return checkCredentials(env_id, env_hash);
	}

	const auto file = db_dir / "api.json";
	if (std::ifstream in{file}) {
		std::stringstream text;
		text << in.rdbuf();
		boost::system::error_code error;
		const json::value saved = json::parse(text.str(), error);
		if (error || !saved.is_object() || !saved.at("api_id").is_number() || !saved.at("api_hash").is_string()) {
			return std::unexpected{file.string() + " is broken, delete it and start again"};
		}
		return checkCredentials(std::to_string(saved.at("api_id").to_number<std::int64_t>()),
			saved.at("api_hash").as_string());
	}

	std::println("The application keys from https://my.telegram.org (API development tools) are needed once.");
	while (true) {
		std::print("api_id: ");
		const auto id = tg::console::readLine();
		std::print("api_hash: ");
		const auto hash = id ? tg::console::readLine() : std::nullopt;
		if (!hash) {
			return std::unexpected{"no api_id and api_hash given"};
		}
		auto credentials = checkCredentials(*id, *hash);
		if (!credentials) {
			std::println("{}, try again.", credentials.error());
			continue;
		}
		std::filesystem::create_directories(db_dir);
		std::ofstream{file} << json::serialize(
			json::object{{"api_id", credentials->api_id}, {"api_hash", credentials->api_hash}});
		std::println("Saved to {}.", file.string());
		return credentials;
	}
}

// a page size is read as int, so that "-1" is an error and not a huge unsigned value
std::expected<std::size_t, std::string> checkCount(std::string_view name, int value, std::size_t least,
	std::string_view reason = {}) {
	if (value < 0 || static_cast<std::size_t>(value) < least) {
		return std::unexpected{std::format("{} must be at least {}{}", name, least, reason)};
	}
	return static_cast<std::size_t>(value);
}

}

int main(int argc, char* argv[]) {
	tg::console::setup();

	const tg::Settings defaults;
	std::string config_file;
	std::string db_dir;
	bool test_dc = false;
	int chats_page_lines = 0;
	int history_page_lines = 0;
	int history_overlap = 0;

	po::options_description command_line_only{"Options"};
	command_line_only.add_options()
		("help,h", "show this help")
		("config", po::value(&config_file)->default_value("tg_client.ini"),
			"file with the options below as name=value lines (optional when it is the default)");
	po::options_description settings{"Options also allowed in the config file"};
	settings.add_options()
		("db-dir", po::value(&db_dir)->default_value("tdlib-db"), "directory of the TDLib database (the login is kept there)")
		("test-dc", po::bool_switch(&test_dc), "use the Telegram test servers")
		("chats-page-lines", po::value(&chats_page_lines)->default_value(static_cast<int>(defaults.chats_page_lines)),
			"console rows of a page of /chats with the page number, the note line, the empty line and the prompt, "
			"so 4 less chats (at least 5)")
		("history-page-lines", po::value(&history_page_lines)->default_value(static_cast<int>(defaults.history_page_lines)),
			"console rows of a chat page with its title, the hint, the note line, the empty line and the prompt, "
			"so 5 less for the messages (at least 6); a photo preview takes all its rows")
		("history-overlap", po::value(&history_overlap)->default_value(static_cast<int>(defaults.history_overlap)),
			"messages of a chat page shown again on the next older page (at most half of the page)");
	po::options_description all;
	all.add(command_line_only).add(settings);

	po::variables_map args;
	try {
		// the command line comes first, so its values win over the file
		po::store(po::parse_command_line(argc, argv, all), args);
		const std::string file = args.at("config").as<std::string>();
		if (std::ifstream in{file}) {
			po::store(po::parse_config_file(in, settings), args);
		} else if (!args.at("config").defaulted()) {
			throw po::error{"cannot read the config file " + file};
		}
		po::notify(args);
	} catch (const po::error& error) {
		std::println(stderr, "{}\nRun tg_client --help to see the options.", error.what());
		return 2;
	}
	if (args.contains("help")) {
		std::cout << "Console Telegram client.\nUsage: tg_client [options]\n"
			<< all << "\nAfter the login:\n"
			<< tg::helpText();
		return 0;
	}

	const auto chats_page = checkCount("chats-page-lines", chats_page_lines, tg::chats_frame_lines + 1,
		" (the page number, the note line, the empty line and the prompt take 4 rows)");
	const auto history_page = checkCount("history-page-lines", history_page_lines, tg::history_frame_lines + 1,
		" (the title, the hint, the note line, the empty line and the prompt take 5 rows)");
	const auto overlap = checkCount("history-overlap", history_overlap, 0);
	for (const auto* count : {&chats_page, &history_page, &overlap}) {
		if (!*count) {
			std::println(stderr, "{}", count->error());
			return 2;
		}
	}

	const auto credentials = obtainCredentials(db_dir);
	if (!credentials) {
		std::println(stderr, "{}", credentials.error());
		return 1;
	}

	tg::App app{tg::Settings{
		.api_id = credentials->api_id,
		.api_hash = credentials->api_hash,
		.db_dir = db_dir,
		.test_dc = test_dc,
		.chats_page_lines = *chats_page,
		.history_page_lines = *history_page,
		.history_overlap = *overlap,
	}};
	app.run();
	return 0;
}
