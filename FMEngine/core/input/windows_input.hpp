#pragma once
#include "../input.hpp"
#include "gamepad.hpp"
#include <windows.h>
#include <chrono>
namespace fm::engine {
bool windowInput(Input& input,UINT message,WPARAM key,LPARAM data);
class Controller {
public:
    explicit Controller(unsigned slot=0) : slot_(slot) {}
    const Gamepad& poll();
private:
    unsigned slot_;
    Gamepad pad_;
    std::chrono::steady_clock::time_point retry_{};
};
}
