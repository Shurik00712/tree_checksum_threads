#include "checksum/BlockingQueue.hpp"

#include <atomic>
#include <cassert>
#include <future>
#include <thread>
#include <vector>

int main() {
    BlockingQueue<int> queue(16);
    std::atomic<int> sum{0};
    std::atomic<int> count{0};
    std::vector<std::thread> consumers;
    for (int i = 0; i < 4; ++i) {
        consumers.emplace_back([&]() {
            while (true) {
                std::optional<int> value = queue.pop();
                if (!value) {
                    break;
                }
                sum.fetch_add(*value);
                count.fetch_add(1);
            }
        });
    }
    for (int i = 1; i <= 1000; ++i) {
        assert(queue.push(i));
    }
    queue.close();
    for (std::thread& thread : consumers) {
        thread.join();
    }
    assert(sum.load() == 500500);
    assert(count.load() == 1000);

    BlockingQueue<int> bounded(1);
    assert(bounded.push(1));
    std::promise<void> pushed;
    std::future<void> future = pushed.get_future();
    std::thread sender([&]() {
        assert(!bounded.push(2));
        pushed.set_value();
    });
    sender.detach();
    bounded.close();
    future.wait();

    BlockingQueue<int> closed(2);
    closed.push(1);
    closed.push(2);
    closed.close();
    assert(closed.pop().value_or(0) == 1);
    assert(closed.pop().value_or(0) == 2);
    assert(!closed.pop().has_value());

    return 0;
}
