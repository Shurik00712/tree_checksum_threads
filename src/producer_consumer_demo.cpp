#include "checksum/BlockingQueue.hpp"
#include "checksum/ConsumableObject.hpp"
#include "checksum/ConsumerGroup.hpp"

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <mutex>
#include <random>
#include <string>
#include <thread>

namespace {

std::mutex log_mutex;

void writeLog(const std::string& message) {
    std::lock_guard<std::mutex> lock(log_mutex);
    std::cout << message << std::endl;
}

struct DemoTask : ConsumableObject {
    int number;
    int delay_min;
    int delay_max;

    DemoTask(int value, int minimum, int maximum)
        : number(value), delay_min(minimum), delay_max(maximum) {}

    bool process() override {
        int thread_id = static_cast<int>(
            std::hash<std::thread::id>{}(std::this_thread::get_id()) % 100000);
        writeLog("поток " + std::to_string(thread_id) +
                 " начал обработку объекта " + std::to_string(number));
        std::random_device random_device;
        std::mt19937 generator(random_device());
        std::uniform_int_distribution<int> delay(delay_min, delay_max);
        std::this_thread::sleep_for(std::chrono::seconds(delay(generator)));
        writeLog("поток " + std::to_string(thread_id) +
                 " завершил обработку объекта " + std::to_string(number));
        return true;
    }
};

int parsePositive(const std::string& value) {
    std::size_t parsed = 0;
    int number = std::stoi(value, &parsed);
    if (parsed != value.size() || number <= 0) {
        throw std::invalid_argument("value must be positive");
    }
    return number;
}

}

int main(int argc, char** argv) {
    std::size_t consumers = 3;
    int objects = 20;
    int delay_min = 5;
    int delay_max = 10;

    try {
        for (int i = 1; i < argc; ++i) {
            std::string argument = argv[i];
            if (argument == "--consumers" && i + 1 < argc)
                consumers = static_cast<std::size_t>(parsePositive(argv[++i]));
            else if (argument == "--objects" && i + 1 < argc)
                objects = parsePositive(argv[++i]);
            else if (argument == "--delay-min-s" && i + 1 < argc)
                delay_min = parsePositive(argv[++i]);
            else if (argument == "--delay-max-s" && i + 1 < argc)
                delay_max = parsePositive(argv[++i]);
            else if (argument == "--help") {
                std::cout << "Использование: " << argv[0]
                          << " [--consumers 3] [--objects 20] [--delay-min-s 5] [--delay-max-s 10]\n";
                return 0;
            } else {
                std::cerr << "Ошибка: неизвестный аргумент " << argument << "\n";
                return 2;
            }
        }
    } catch (const std::exception& error) {
        std::cerr << "Ошибка: " << error.what() << "\n";
            return 2;
    }

    if (delay_min > delay_max) {
        std::cerr << "Ошибка: минимальная задержка больше максимальной\n";
        return 2;
    }

    BlockingQueue<std::unique_ptr<ConsumableObject>> queue(8);
    std::atomic<bool> stopped{false};
    std::exception_ptr error;
    std::mutex error_mutex;

    auto on_error = [&](std::exception_ptr value) {
        std::lock_guard<std::mutex> lock(error_mutex);
        if (!error) {
            error = value;
        }
        stopped.store(true, std::memory_order_relaxed);
        queue.close();
    };

    ConsumerGroup group(
        consumers,
        queue,
        [&](std::unique_ptr<ConsumableObject>& object, std::size_t) {
            return !stopped.load(std::memory_order_relaxed) && object->process();
        },
        []() {},
        on_error);
    group.start();

    for (int i = 1; i <= objects && !stopped.load(std::memory_order_relaxed); ++i) {
        std::unique_ptr<ConsumableObject> task(new DemoTask(i, delay_min, delay_max));
        if (!queue.push(std::move(task))) {
            break;
        }
    }
    queue.close();
    group.join();

    if (error) {
        std::rethrow_exception(error);
    }
    return 0;
}
