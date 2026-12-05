#include "gamepad.hpp"
#include <cmath>
#include <algorithm>
namespace fm::engine {
namespace {
Point stick(std::int16_t x,std::int16_t y,float deadzone) {
    const float magnitude=std::hypot(static_cast<float>(x),static_cast<float>(y));
    if(magnitude<=deadzone) return {};
    const float scale=std::min(1.f,(magnitude-deadzone)/(32767.f-deadzone))/magnitude;
    return {x*scale,y*scale};
}
float trigger(std::uint8_t value) { return value>30 ? (value-30)/225.f : 0.f; }
}
void Gamepad::update(std::optional<PadSample> sample) {
    connected_=sample.has_value();
    const auto raw=sample.value_or(PadSample{});
    pressed_=raw.buttons & ~held_;
    released_=held_ & ~raw.buttons;
    held_=raw.buttons;
    leftStick=stick(raw.lx,raw.ly,7849);
    rightStick=stick(raw.rx,raw.ry,8689);
    leftTrigger=trigger(raw.lt); rightTrigger=trigger(raw.rt);
}
}
