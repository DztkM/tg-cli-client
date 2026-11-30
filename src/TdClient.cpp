#include "TdClient.hpp"

#include "tdjson.hpp"

#include <chrono>

namespace tg {

namespace json = boost::json;

namespace {

using namespace std::chrono_literals;
constexpr std::chrono::duration<double> receive_timeout = 200ms;

int createClient() {
	// TDLib writes its own log to stderr, only fatal errors are kept there;
	td_execute(R"({"@type":"setLogVerbosityLevel","new_verbosity_level":0})");
	return td_create_client_id();
}

}

TdClient::TdClient(std::function<void(json::object)> on_receive) :
	client_id_{createClient()},
	on_receive_{std::move(on_receive)},
	receiver_{[this](std::stop_token stop) { receive(std::move(stop)); }} {}

bool TdClient::handleAnswer(const json::object& object) {
	const json::value* extra = object.if_contains("@extra");
	if (extra == nullptr || !extra->is_number()) {
		return false;
	}
	const auto found = callbacks_.find(extra->to_number<std::uint64_t>());
	if (found == callbacks_.end()) {
		return false;
	}
	// taken out first: the callback may send a new request, which changes the map
	Callback callback = std::move(found->second);
	callbacks_.erase(found);
	callback(object);
	return true;
}

void TdClient::post(const json::object& request) {
	td_send(client_id_, json::serialize(request).c_str());
}

void TdClient::receive(std::stop_token stop) {
	// a short timeout, so the thread notices the stop request quickly
	while (!stop.stop_requested()) {
		const char* raw = td_receive(receive_timeout.count());
		if (raw == nullptr) {
			continue;
		}
		boost::system::error_code error;
		json::value value = json::parse(raw, error);
		if (!error && value.is_object()) {
			on_receive_(std::move(value.as_object()));
		}
	}
}

}
