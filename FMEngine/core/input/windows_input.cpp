#include "windows_input.hpp"
#include <windowsx.h>
#include <Xinput.h>
namespace fm::engine {
bool windowInput(Input& input,UINT msg,WPARAM key,LPARAM info) {
    switch(msg) {
    case WM_KEYDOWN: case WM_KEYUP:
        if(key<256) input.key(static_cast<unsigned char>(key),msg==WM_KEYDOWN);
        return true;
    case WM_KILLFOCUS: input.releaseAll(); break;
    case WM_MOUSEMOVE:
        input.movePointer({static_cast<float>(GET_X_LPARAM(info)),static_cast<float>(GET_Y_LPARAM(info))}); break;
    case WM_LBUTTONDOWN: case WM_LBUTTONUP: input.key(VK_LBUTTON,msg==WM_LBUTTONDOWN); break;
    case WM_RBUTTONDOWN: case WM_RBUTTONUP: input.key(VK_RBUTTON,msg==WM_RBUTTONDOWN); break;
    case WM_MBUTTONDOWN: case WM_MBUTTONUP: input.key(VK_MBUTTON,msg==WM_MBUTTONDOWN); break;
    case WM_MOUSEWHEEL: input.scroll(static_cast<float>(GET_WHEEL_DELTA_WPARAM(key))/WHEEL_DELTA); break;
    default: break;
    }
    return false;
}
const Gamepad& Controller::poll() {
    const auto now=std::chrono::steady_clock::now();
    XINPUT_STATE state{};
    if(now>=retry_ && XInputGetState(slot_,&state)==ERROR_SUCCESS) {
        const auto& g=state.Gamepad;
        pad_.update(PadSample{g.wButtons,g.sThumbLX,g.sThumbLY,g.sThumbRX,g.sThumbRY,
                              g.bLeftTrigger,g.bRightTrigger});
    } else {
        pad_.update(std::nullopt);
        if(now>=retry_) retry_=now+std::chrono::seconds(1);
    }
    return pad_;
}
}
