#include "checksum/ConsumerGroup.hpp"

ConsumerGroup::ConsumerGroup(
    std::size_t count,
    BlockingQueue<std::unique_ptr<ConsumableObject>>& input,
    std::function<bool(std::unique_ptr<ConsumableObject>&, std::size_t)> consume,
    std::function<void()> last_finished,
    std::function<void(std::exception_ptr)> exception_handler)
    : count_(count),
      input_(input),
      consume_(std::move(consume)),
      last_finished_(std::move(last_finished)),
      exception_handler_(std::move(exception_handler)) {}

void ConsumerGroup::start() {
    if (count_ == 0) {
        count_ = 1;
    }
    active_.store(count_, std::memory_order_relaxed);
    for (std::size_t i = 0; i < count_; ++i) {
        threads_.emplace_back([this, i]() {
            while (true) {
                std::optional<std::unique_ptr<ConsumableObject>> item = input_.pop();
                if (!item.has_value()) {
                    break;
                }
                try {
                    if (!consume_(item.value(), i)) {
                        break;
                    }
                } catch (...) {
                    exception_handler_(std::current_exception());
                    break;
                }
            }
            std::size_t remaining = active_.fetch_sub(1, std::memory_order_acq_rel) - 1;
            if (remaining == 0) {
                last_finished_();
            }
        });
    }
}

void ConsumerGroup::join() {
    for (std::thread& thread : threads_) {
        if (thread.joinable()) {
            thread.join();
        }
    }
}

std::size_t ConsumerGroup::activeCount() const {
    return active_.load(std::memory_order_relaxed);
}
