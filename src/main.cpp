// tg_client: a console Telegram client on TDLib.
#include "App.hpp"
#include "Console.hpp"

#include <boost/json.hpp>
#include <boost/program_options.hpp>

#include <charconv>
#include <cstdlib>
#include <expected>
#include <filesystem>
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

}

int main(int argc, char* argv[]) {
	tg::console::setup();

	std::string db_dir;
	po::options_description options{"Options"};
	options.add_options()
		("help,h", "show this help")
		("db-dir", po::value(&db_dir)->default_value("tdlib-db"), "directory of the TDLib database (the login is kept there)")
		("test-dc", "use the Telegram test servers");

	po::variables_map args;
	try {
		po::store(po::parse_command_line(argc, argv, options), args);
		po::notify(args);
	} catch (const po::error& error) {
		std::println(stderr, "{}\nRun tg_client --help to see the options.", error.what());
		return 2;
	}
	if (args.contains("help")) {
		std::cout << "Console Telegram client.\nUsage: tg_client [options]\n\n"
			<< options << "\nAfter the login:\n"
			<< tg::helpText();
		return 0;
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
		.test_dc = args.contains("test-dc"),
	}};
	app.run();
	return 0;
}
