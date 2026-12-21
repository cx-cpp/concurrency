#pragma once
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <utility>

namespace cx::concurrency {

// A bounded FIFO queue between threads. Copies share the same queue, so pass it by value.
template <class T> class Channel {
public:
    explicit Channel(std::size_t capacity) : state_(std::make_shared<State>(capacity)) {
        if (capacity == 0) throw std::invalid_argument("concurrency: channel capacity is 0");
    }

    // Waits while the channel is full. False when it is closed; the value is dropped then.
    bool push(T value) const {
        std::unique_lock lock(state_->mutex);
        state_->space.wait(lock, [this] { return state_->closed || state_->items.size() < state_->capacity; });
        return add(lock, std::move(value));
    }

    // Never waits for space. False when the channel is full or closed; the value is dropped then.
    bool try_push(T value) const {
        std::unique_lock lock(state_->mutex);
        if (state_->items.size() >= state_->capacity) return false;
        return add(lock, std::move(value));
    }

    // Waits for a value. Empty once the channel is closed and drained.
    std::optional<T> pop() const {
        std::unique_lock lock(state_->mutex);
        state_->ready.wait(lock, [this] { return state_->closed || !state_->items.empty(); });
        return take(lock);
    }

    // Empty when there is nothing to take right now.
    std::optional<T> try_pop() const {
        std::unique_lock lock(state_->mutex);
        return take(lock);
    }

    // No more pushes; values already inside can still be popped. Wakes every waiting thread.
    void close() const {
        {
            const std::lock_guard lock(state_->mutex);
            state_->closed = true;
        }
        state_->space.notify_all();
        state_->ready.notify_all();
    }

private:
    struct State {
        explicit State(std::size_t capacity) : capacity(capacity) {}
        const std::size_t capacity;
        std::mutex mutex;
        std::condition_variable space, ready;
        std::deque<T> items;
        bool closed = false;
    };

    bool add(std::unique_lock<std::mutex> &lock, T value) const {
        if (state_->closed) return false;
        state_->items.push_back(std::move(value));
        lock.unlock();
        state_->ready.notify_one();
        return true;
    }

    std::optional<T> take(std::unique_lock<std::mutex> &lock) const {
        if (state_->items.empty()) return std::nullopt;
        std::optional<T> value(std::move(state_->items.front()));
        state_->items.pop_front();
        lock.unlock();
        state_->space.notify_one();
        return value;
    }

    std::shared_ptr<State> state_;
};

} // namespace cx::concurrency
