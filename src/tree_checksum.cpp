#include "checksum/BlockingQueue.hpp"
#include "checksum/ConsumableObject.hpp"
#include "checksum/ConsumerGroup.hpp"
#include "checksum/Sha256.hpp"

#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#endif

namespace fs = std::filesystem;

std::string errorReason(int error_number) {
#ifdef _MSC_VER
    char buffer[256];
    if (strerror_s(buffer, sizeof(buffer), error_number) == 0) {
        return "errno " + std::to_string(error_number) + ": " + buffer;
    }
    return "errno " + std::to_string(error_number);
#else
    return "errno " + std::to_string(error_number) + ": " + std::strerror(error_number);
#endif
}

struct PipelineResult {
    std::string relative_path;
    std::uint64_t size = 0;
    std::string digest;
    std::string error;
};

struct HashTask : ConsumableObject {
    fs::path full_path;
    std::string relative_path;
    std::size_t block_size;
    PipelineResult result;

    HashTask(fs::path full, std::string relative, std::size_t block)
        : full_path(std::move(full)),
          relative_path(std::move(relative)),
          block_size(block) {}

    bool process() override {
        std::ifstream file(full_path, std::ios::binary);
        if (!file) {
            result.relative_path = relative_path;
            result.error = errorReason(errno);
            return true;
        }
        std::vector<std::uint8_t> buffer(block_size);
        Sha256 sha;
        std::uint64_t size = 0;
        while (file) {
            file.read(reinterpret_cast<char*>(buffer.data()), static_cast<std::streamsize>(buffer.size()));
            std::streamsize count = file.gcount();
            if (count > 0) {
                sha.update(buffer.data(), static_cast<std::size_t>(count));
                size += static_cast<std::uint64_t>(count);
            }
        }
        if (file.bad()) {
            result.relative_path = relative_path;
            result.error = errorReason(errno);
            return true;
        }
        result.relative_path = relative_path;
        result.size = size;
        result.digest = sha.final();
        return true;
    }
};

struct Statistics {
    std::atomic<std::uint64_t> total_files{0};
    std::atomic<std::uint64_t> total_bytes{0};
    std::atomic<std::uint64_t> processed{0};
    std::atomic<std::uint64_t> errors{0};
    std::atomic<std::uint64_t> scan_seconds_div1000{0};
};

void printUsage(const char* program) {
    std::cout << "Использование: " << program
              << " --root DIR --output-dir DIR [--threads K] [--block-size N]"
              << " [--queue-capacity C] [--find HASH_PREFIX]\n";
}

std::uint64_t parseSize(const std::string& value) {
    std::size_t parsed = 0;
    std::uint64_t number = std::stoull(value, &parsed);
    if (parsed != value.size()) {
        throw std::invalid_argument("invalid number");
    }
    if (number == 0) {
        throw std::invalid_argument("number must be positive");
    }
    return number;
}

std::string relativeUtf8(const fs::path& root, const fs::path& path) {
    fs::path relative = fs::relative(path, root);
    return relative.generic_string();
}

int main(int argc, char** argv) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    fs::path root;
    fs::path output;
    std::size_t threads = std::max<std::size_t>(1, std::thread::hardware_concurrency());
    std::size_t block_size = 1024 * 1024;
    std::size_t queue_capacity = 64;
    std::string find_prefix;

    try {
        for (int i = 1; i < argc; ++i) {
            std::string argument = argv[i];
            if (argument == "--root" && i + 1 < argc)
                root = argv[++i];
            else if (argument == "--output-dir" && i + 1 < argc)
                output = argv[++i];
            else if (argument == "--threads" && i + 1 < argc)
                threads = static_cast<std::size_t>(parseSize(argv[++i]));
            else if (argument == "--block-size" && i + 1 < argc)
                block_size = static_cast<std::size_t>(parseSize(argv[++i]));
            else if (argument == "--queue-capacity" && i + 1 < argc)
                queue_capacity = static_cast<std::size_t>(parseSize(argv[++i]));
            else if (argument == "--find" && i + 1 < argc)
                find_prefix = argv[++i];
            else if (argument == "--help") {
                printUsage(argv[0]);
                return 0;
            } else {
                std::cerr << "Ошибка: неизвестный аргумент " << argument << "\n";
                printUsage(argv[0]);
                return 2;
            }
        }
    } catch (const std::exception& error) {
        std::cerr << "Ошибка: " << error.what() << "\n";
        printUsage(argv[0]);
        return 2;
    }

    if (root.empty() || output.empty()) {
        std::cerr << "Ошибка: нужны --root и --output-dir\n";
        printUsage(argv[0]);
        return 2;
    }
    if (!fs::is_directory(root)) {
        std::cerr << "Ошибка: корневой каталог не найден\n";
        return 2;
    }

    fs::path root_absolute = fs::absolute(root).lexically_normal();
    fs::path output_absolute = fs::absolute(output).lexically_normal();
    fs::path current = output_absolute;
    while (!current.empty()) {
        if (current == root_absolute) {
            std::cerr << "Ошибка: каталог вывода не должен находиться внутри корня\n";
            return 2;
        }
        fs::path parent = current.parent_path();
        if (parent == current) {
            break;
        }
        current = parent;
    }
    std::error_code directory_error;
    fs::create_directories(output_absolute, directory_error);
    if (directory_error) {
        std::cerr << "Ошибка создания каталога вывода: " << directory_error.message() << "\n";
        return 2;
    }

    BlockingQueue<std::unique_ptr<ConsumableObject>> tasks(queue_capacity);
    BlockingQueue<PipelineResult> results(queue_capacity);
    std::atomic<bool> stop{false};
    std::exception_ptr pipeline_error;
    std::mutex error_mutex;

    auto stopPipeline = [&]() {
        stop.store(true, std::memory_order_relaxed);
        tasks.close();
        results.close();
    };
    auto handleException = [&](std::exception_ptr error) {
        std::lock_guard<std::mutex> lock(error_mutex);
        if (!pipeline_error) {
            pipeline_error = error;
        }
        stopPipeline();
    };

    Statistics statistics;
    std::map<std::string, PipelineResult> records;
    std::vector<std::string> errors;
    std::vector<std::atomic<std::uint64_t>> consumer_counts(threads);
    auto pipeline_started = std::chrono::steady_clock::now();

    std::thread producer([&]() {
        try {
            auto started = std::chrono::steady_clock::now();
            fs::recursive_directory_iterator iterator(root_absolute, fs::directory_options::skip_permission_denied);
            fs::recursive_directory_iterator end;
            while (iterator != end && !stop.load(std::memory_order_relaxed)) {
                fs::directory_entry entry = *iterator;
                fs::file_status status = entry.symlink_status();
                if (fs::is_symlink(status)) {
                    if (fs::is_directory(status)) {
                        iterator.disable_recursion_pending();
                    }
                } else if (fs::is_regular_file(status)) {
                    std::uint64_t size = entry.file_size();
                    statistics.total_files.fetch_add(1, std::memory_order_relaxed);
                    statistics.total_bytes.fetch_add(size, std::memory_order_relaxed);
                    std::string relative = relativeUtf8(root_absolute, entry.path());
                    std::unique_ptr<ConsumableObject> object(
                        new HashTask(entry.path(), relative, block_size));
                    tasks.push(std::move(object));
                } else if (fs::is_directory(status)) {
                } else {
                    statistics.total_files.fetch_add(1, std::memory_order_relaxed);
                }
                ++iterator;
            }
            auto finished = std::chrono::steady_clock::now();
            statistics.scan_seconds_div1000.store(
                std::chrono::duration_cast<std::chrono::milliseconds>(finished - started).count(),
                std::memory_order_relaxed);
            tasks.close();
        } catch (...) {
            handleException(std::current_exception());
        }
    });

    ConsumerGroup consumers(
        threads,
        tasks,
        [&](std::unique_ptr<ConsumableObject>& object, std::size_t consumer_id) {
            if (stop.load(std::memory_order_relaxed)) {
                return false;
            }
            HashTask* task = dynamic_cast<HashTask*>(object.get());
            if (!task) {
                throw std::runtime_error("unknown task");
            }
            task->process();
            PipelineResult result = std::move(task->result);
            if (!results.push(std::move(result))) {
                return false;
            }
            statistics.processed.fetch_add(1, std::memory_order_relaxed);
            if (!result.error.empty()) {
                statistics.errors.fetch_add(1, std::memory_order_relaxed);
            }
            consumer_counts[consumer_id].fetch_add(1, std::memory_order_relaxed);
            return true;
        },
        [&]() { results.close(); },
        handleException);
    consumers.start();

    std::thread aggregator([&]() {
        while (true) {
            std::optional<PipelineResult> result = results.pop();
            if (!result.has_value()) {
                break;
            }
            if (!result->error.empty()) {
                errors.push_back(result->relative_path + ": " + result->error);
            } else {
                records.emplace(result->relative_path, std::move(*result));
            }
        }
    });

    producer.join();
    consumers.join();
    aggregator.join();

    if (pipeline_error) {
        std::rethrow_exception(pipeline_error);
    }

    auto pipeline_finished = std::chrono::steady_clock::now();
    std::uint64_t hash_ms =
        std::chrono::duration_cast<std::chrono::milliseconds>(pipeline_finished - pipeline_started).count();
    auto write_started = std::chrono::steady_clock::now();
    std::ofstream manifest(output_absolute / "manifest.sha256", std::ios::binary | std::ios::trunc);
    if (!manifest) {
        std::cerr << "Ошибка: не удалось создать manifest.sha256\n";
        return 2;
    }
    for (const auto& item : records) {
        manifest << item.second.digest << "  " << item.first << "\n";
    }
    manifest.close();
    if (!manifest) {
        std::cerr << "Ошибка записи manifest.sha256\n";
        return 2;
    }
    std::ofstream error_file(output_absolute / "errors.txt", std::ios::binary | std::ios::trunc);
    for (const std::string& error : errors) {
        error_file << error << "\n";
    }
    error_file.close();
    auto finished = std::chrono::steady_clock::now();
    std::uint64_t write_ms =
        std::chrono::duration_cast<std::chrono::milliseconds>(finished - write_started).count();
    std::cout << "Всего файлов: " << statistics.total_files.load() << "\n";
    std::cout << "Всего байт: " << statistics.total_bytes.load() << "\n";
    std::cout << "Обработано: " << statistics.processed.load() << "\n";
    std::cout << "Ошибок: " << statistics.errors.load() << "\n";
    std::cout << "Максимальная заполненность задач: " << tasks.highWatermark() << "\n";
    std::cout << "Максимальная заполненность результатов: " << results.highWatermark() << "\n";
    for (std::size_t i = 0; i < threads; ++i) {
        std::cout << "Потребитель " << i + 1 << ": " << consumer_counts[i].load() << "\n";
    }
    std::cout << "Время сканирования: " << statistics.scan_seconds_div1000.load() << " мс\n";
    std::cout << "Время хэширования: " << hash_ms << " мс\n";
    std::cout << "Время записи: " << write_ms << " мс\n";

    if (!find_prefix.empty()) {
        for (const auto& item : records) {
            if (item.second.digest.rfind(find_prefix, 0) == 0) {
                std::cout << item.first << "\n";
            }
        }
    }
    return pipeline_error ? 1 : 0;
}
