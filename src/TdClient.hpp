#pragma once

#include <boost/json.hpp>

#include <concepts>
#include <cstdint>
#include <functional>
#include <stop_token>
#include <thread>
#include <unordered_map>
#include <utility>

namespace tg {

// A TDLib client on top of tdjson.
// Answers to our requests are matched with their callbacks by @extra in handleAnswer(),
// which is called by the main thread, so the callbacks run there and need no mutex.
class TdClient {
public:
	// gets the answer, which can also be {"@type": "error", "code": ..., "message": ...}
	using Callback = std::move_only_function<void(const boost::json::object&)>;

	// on_receive is called from the background thread
	explicit TdClient(std::function<void(boost::json::object)> on_receive);
	TdClient(const TdClient&) = delete;
	TdClient& operator=(const TdClient&) = delete;

	template <class F>
		requires std::invocable<F&, const boost::json::object&>
	void send(boost::json::object request, F&& on_answer) {
		const std::uint64_t extra = next_extra_++;
		request["@extra"] = extra;
		callbacks_.emplace(extra, Callback{std::forward<F>(on_answer)});
		post(request);
	}

	void send(boost::json::object request) {
		send(std::move(request), [](const boost::json::object&) {});
	}

	// runs the callback when the object is an answer to our request; false for updates
	bool handleAnswer(const boost::json::object& object);

private:
	void post(const boost::json::object& request);
	void receive(std::stop_token stop);

	int client_id_;
	std::uint64_t next_extra_ = 1;
	std::unordered_map<std::uint64_t, Callback> callbacks_;
	std::function<void(boost::json::object)> on_receive_;
	std::jthread receiver_;
};

}
