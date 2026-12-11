#pragma once

#include <atomic>
#include <condition_variable>
#include <mutex>
#include <optional>
#include <queue>

template <typename T>
class BlockingQueue {
public:
    explicit BlockingQueue(std::size_t capacity)
        : capacity_(capacity == 0 ? 1 : capacity) {}

    bool push(T value) {
        std::unique_lock<std::mutex> lock(mutex_);
        not_full_.wait(lock, [this]() { return closed_.load() || queue_.size() < capacity_; });
        if (closed_.load()) {
            return false;
        }
        queue_.push(std::move(value));
        std::size_t size = queue_.size();
        if (size > high_watermark_) {
            high_watermark_.store(size, std::memory_order_relaxed);
        }
        not_empty_.notify_one();
        return true;
    }

    std::optional<T> pop() {
        std::unique_lock<std::mutex> lock(mutex_);
        not_empty_.wait(lock, [this]() { return closed_.load() || !queue_.empty(); });
        if (queue_.empty()) {
            return std::nullopt;
        }
        T value = std::move(queue_.front());
        queue_.pop();
        not_full_.notify_one();
        return std::optional<T>(std::move(value));
    }

    void close() {
        std::lock_guard<std::mutex> lock(mutex_);
        closed_.store(true, std::memory_order_relaxed);
        not_empty_.notify_all();
        not_full_.notify_all();
    }

    std::size_t highWatermark() const {
        return high_watermark_.load(std::memory_order_relaxed);
    }

private:
    std::size_t capacity_;
    mutable std::mutex mutex_;
    std::condition_variable not_empty_;
    std::condition_variable not_full_;
    std::queue<T> queue_;
    std::atomic<bool> closed_{false};
    std::atomic<std::size_t> high_watermark_{0};
};
