#pragma once
#include <bit>
#include <cstdint>
#include <span>
#include <vector>
#include <stdexcept>
#include <utility>

namespace fm::binary {
class Writer {
public:
    void u32(std::uint32_t value) {
        for(int shift : {24,16,8,0}) data_.push_back(static_cast<std::uint8_t>(value>>shift));
    }
    void f32(float value) { u32(std::bit_cast<std::uint32_t>(value)); }
    std::vector<std::uint8_t> finish() && { return std::move(data_); }
private:
    std::vector<std::uint8_t> data_;
};
class Reader {
public:
    explicit Reader(std::span<const std::uint8_t> bytes) : remaining_(bytes) {}
    std::uint32_t u32() {
        if(remaining_.size()<4) throw std::invalid_argument("Truncated record");
        std::uint32_t value=0;
        for(auto byte:remaining_.first(4)) value=(value<<8)|byte;
        remaining_=remaining_.subspan(4);
        return value;
    }
    float f32() { return std::bit_cast<float>(u32()); }
    bool done() const { return remaining_.empty(); }
private:
    std::span<const std::uint8_t> remaining_;
};
}
