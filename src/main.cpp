// Check program: it does not log in to Telegram, it only confirms
// that tdjson is linked, responds and closes cleanly.
#include "tdjson.hpp"

#include <boost/json.hpp>
#include <boost/program_options.hpp>

#include <windows.h>

#include <chrono>
#include <iostream>
#include <string_view>

namespace json = boost::json;
namespace po = boost::program_options;

int main(int argc, char* argv[]) {
    // TDLib returns text in UTF-8
    SetConsoleOutputCP(CP_UTF8);

    po::options_description options("Options");
    options.add_options()("help,h", "show this help");

    po::variables_map args;
    try {
        po::store(po::parse_command_line(argc, argv, options), args);
        po::notify(args);
    } catch (const po::error& e) {
        std::cerr << e.what() << "\n\n" << options;
        return 2;
    }

    if (args.contains("help")) {
        std::cout << "Usage: tg_client [options]\n\n" << options;
        return 0;
    }

    // synchronous request - works without a client
    std::cout << td_execute(R"({"@type":"setLogVerbosityLevel","new_verbosity_level":1})") << '\n';

    const int client = td_create_client_id();
    td_send(client, R"({"@type":"getOption","name":"version","@extra":"version"})");

    // td_receive can return nullptr immediately, not only after the timeout expires
    // (e.g. while the client is closing), so we track the time limit ourselves
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    bool closing = false;

    while (std::chrono::steady_clock::now() < deadline) {
        const char* raw = td_receive(1.0);
        if (raw == nullptr) {
            continue;
        }

        const json::value event = json::parse(raw);
        const json::object& object = event.as_object();

        // the response to our request is recognized by @extra
        const json::value* extra = object.if_contains("@extra");
        if (extra != nullptr && extra->is_string() && extra->get_string() == "version") {
            // operator<< for json::string prints JSON (with quotes), so go through string_view
            std::cout << "TDLib version: " << std::string_view{object.at("value").as_string()} << '\n';
            continue;
        }

        if (object.at("@type").as_string() != "updateAuthorizationState") {
            continue;
        }

        const std::string_view state = object.at("authorization_state").at("@type").as_string();
        std::cout << "Authorization state: " << state << '\n';

        if (state == "authorizationStateWaitTdlibParameters" && !closing) {
            // the client is alive; close it properly instead of just ending the process
            closing = true;
            td_send(client, R"({"@type":"close"})");
        } else if (state == "authorizationStateClosed") {
            std::cout << "TDLib works correctly\n";
            return 0;
        }
    }

    std::cerr << "Timeout - TDLib is not responding\n";
    return 1;
}
