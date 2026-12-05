#pragma once
#include <cstdint>
#include <memory>
#include <span>

namespace fm::audio {
class Device {
public:
    using Clip = std::size_t;
    Device();
    ~Device();
    bool available() const;
    Clip load(std::span<const std::int16_t> mono, unsigned sampleRate);
    bool play(Clip clip);
    void mute(bool value);
    std::uint64_t samplesPlayed(Clip clip) const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
