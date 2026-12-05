#pragma once
#include "point.hpp"
#include <bitset>

namespace fm::engine {
class Input {
public:
    using Key = unsigned char;
    void beginFrame() { pressed_.reset(); released_.reset(); wheel_=0; }
    void key(Key key, bool down) {
        if (held_[key] == down) return;
        held_.set(key,down);
        if (down) pressed_.set(key); else released_.set(key);
    }
    void releaseAll() { released_ |= held_; held_.reset(); }
    bool held(Key k) const { return held_[k]; }
    bool pressed(Key k) const { return pressed_[k]; }
    bool released(Key k) const { return released_[k]; }
    void movePointer(Point pixels) { pointer_=pixels; }
    Point pointer() const { return pointer_; }
    void scroll(float steps) { wheel_+=steps; }
    float wheel() const { return wheel_; }
private:
    std::bitset<256> held_,pressed_,released_;
    Point pointer_{};
    float wheel_=0;
};
}
