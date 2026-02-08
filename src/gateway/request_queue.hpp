#pragma once

#include <condition_variable>
#include <deque>
#include <mutex>
#include <optional>

namespace engine {

template<typename T>
class RequestQueue {
public:
    void push(T item) {
        {
            std::lock_guard lock(mutex_);
            queue_.push_back(std::move(item));
        }
        cv_.notify_one();
    }

    // Blocking pop — waits until an item is available.
    T pop() {
        std::unique_lock lock(mutex_);
        cv_.wait(lock, [this] { return !queue_.empty() || stopped_; });
        if (stopped_ && queue_.empty()) {
            return T{};  // Sentinel on shutdown
        }
        T item = std::move(queue_.front());
        queue_.pop_front();
        return item;
    }

    // Non-blocking try_pop.
    std::optional<T> try_pop() {
        std::lock_guard lock(mutex_);
        if (queue_.empty()) return std::nullopt;
        T item = std::move(queue_.front());
        queue_.pop_front();
        return item;
    }

    void stop() {
        {
            std::lock_guard lock(mutex_);
            stopped_ = true;
        }
        cv_.notify_all();
    }

    [[nodiscard]] bool is_stopped() const {
        std::lock_guard lock(mutex_);
        return stopped_;
    }

    [[nodiscard]] size_t size() const {
        std::lock_guard lock(mutex_);
        return queue_.size();
    }

private:
    std::deque<T> queue_;
    mutable std::mutex mutex_;
    std::condition_variable cv_;
    bool stopped_{false};
};

} // namespace engine
