#pragma once
#include "../point.hpp"
#include <cstdint>
#include <optional>

namespace fm::engine {
struct PadSample {
    std::uint16_t buttons{};
    std::int16_t lx{},ly{},rx{},ry{};
    std::uint8_t lt{},rt{};
};
class Gamepad {
public:
    void update(std::optional<PadSample> sample);
    bool connected() const { return connected_; }
    bool pressed(std::uint16_t mask) const { return (pressed_&mask)!=0; }
    bool released(std::uint16_t mask) const { return (released_&mask)!=0; }
    bool held(std::uint16_t mask) const { return (held_&mask)!=0; }
    Point leftStick{},rightStick{};
    float leftTrigger=0,rightTrigger=0;
private:
    bool connected_=false;
    std::uint16_t held_=0,pressed_=0,released_=0;
};
}
