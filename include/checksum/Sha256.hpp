#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

class Sha256 {
public:
    Sha256();
    void update(const std::uint8_t* data, std::size_t length);
    void update(const void* data, std::size_t length);
    std::string final();

private:
    void transform(const std::uint8_t* block);

    std::array<std::uint64_t, 8> state_;
    std::array<std::uint8_t, 64> buffer_;
    std::size_t buffer_size_;
    std::uint64_t bit_count_;
};
