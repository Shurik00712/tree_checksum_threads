#pragma once

#include "BlockingQueue.hpp"
#include "ConsumableObject.hpp"

#include <atomic>
#include <exception>
#include <functional>
#include <memory>
#include <thread>
#include <vector>

class ConsumerGroup {
public:
    ConsumerGroup(
        std::size_t count,
        BlockingQueue<std::unique_ptr<ConsumableObject>>& input,
        std::function<bool(std::unique_ptr<ConsumableObject>&, std::size_t)> consume,
        std::function<void()> last_finished,
        std::function<void(std::exception_ptr)> exception_handler);

    void start();
    void join();
    std::size_t activeCount() const;

private:
    std::size_t count_;
    BlockingQueue<std::unique_ptr<ConsumableObject>>& input_;
    std::function<bool(std::unique_ptr<ConsumableObject>&, std::size_t)> consume_;
    std::function<void()> last_finished_;
    std::function<void(std::exception_ptr)> exception_handler_;
    std::vector<std::thread> threads_;
    std::atomic<std::size_t> active_{0};
};
