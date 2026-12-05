#pragma once

#include <windows.h>
#define GL_GLEXT_PROTOTYPES
#include <GL/glcorearb.h>
#include <GL/wglext.h>
#include <stdexcept>
#include <string>

namespace fm {

template<class T>
T glProc(const char* name) {
    const PROC proc = wglGetProcAddress(name);
    const auto value = reinterpret_cast<INT_PTR>(proc);
    if (!proc || value == 1 || value == 2 || value == 3 || value == -1)
        throw std::runtime_error(std::string("OpenGL entry point missing: ") + name);
    return reinterpret_cast<T>(proc);
}

class Surface {
public:
    Surface(WNDPROC handler, int width, int height, const wchar_t* title = L"FMEngine");
    ~Surface();
    Surface(const Surface&) = delete;
    Surface& operator=(const Surface&) = delete;
    HWND window() const { return window_; }
    void present() const;

private:
    void release() noexcept;
    HINSTANCE instance_ = nullptr;
    ATOM windowClass_ = 0;
    HWND window_ = nullptr;
    HDC dc_ = nullptr;
    HGLRC context_ = nullptr;
};
}
