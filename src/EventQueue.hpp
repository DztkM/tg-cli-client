#pragma once

#include <condition_variable>
#include <deque>
#include <mutex>
#include <utility>

namespace tg {

// Thread-safe FIFO queue: the TDLib and console threads push, the main thread pops.
template <class T>
class EventQueue {
public:
	void push(T item) {
		{
			std::lock_guard lock{mutex_};
			items_.push_back(std::move(item));
		}
		ready_.notify_one();
	}

	T pop() {
		std::unique_lock lock{mutex_};
		ready_.wait(lock, [this] { return !items_.empty(); });
		T item = std::move(items_.front());
		items_.pop_front();
		return item;
	}

private:
	std::mutex mutex_;
	std::condition_variable ready_;
	std::deque<T> items_;
};

}
