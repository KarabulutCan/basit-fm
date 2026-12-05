#include "native_gl.hpp"

extern "C" {
__declspec(dllexport) DWORD NvOptimusEnablement = 1;
__declspec(dllexport) DWORD AmdPowerXpressRequestHighPerformance = 1;
}

namespace fm {
Surface::Surface(WNDPROC handler, int width, int height, const wchar_t* title) {
    try {
        instance_ = GetModuleHandleW(nullptr);
        WNDCLASSW wc{};
        wc.style = CS_OWNDC;
        wc.lpfnWndProc = handler;
        wc.hInstance = instance_;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = L"FMEngineSurface";
        windowClass_ = RegisterClassW(&wc);
        if (!windowClass_) throw std::runtime_error("RegisterClassW failed");
        RECT area{0, 0, width, height};
        const DWORD style = WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN | WS_CLIPSIBLINGS;
        AdjustWindowRect(&area, style, FALSE);
        window_ = CreateWindowW(wc.lpszClassName, title, style,
            CW_USEDEFAULT, CW_USEDEFAULT, area.right - area.left, area.bottom - area.top,
            nullptr, nullptr, instance_, nullptr);
        if (!window_) throw std::runtime_error("CreateWindowW failed");
        dc_ = GetDC(window_);
        if (!dc_) throw std::runtime_error("GetDC failed");

        PIXELFORMATDESCRIPTOR request{};
        request.nSize = sizeof(request);
        request.nVersion = 1;
        request.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
        request.iPixelType = PFD_TYPE_RGBA;
        request.cColorBits = 32;
        request.iLayerType = PFD_MAIN_PLANE;
        const int format = ChoosePixelFormat(dc_, &request);
        PIXELFORMATDESCRIPTOR actual{};
        if (!format || !DescribePixelFormat(dc_, format, sizeof(actual), &actual) ||
            (actual.dwFlags & request.dwFlags) != request.dwFlags ||
            actual.iPixelType != PFD_TYPE_RGBA || !SetPixelFormat(dc_, format, &actual))
            throw std::runtime_error("No double-buffered OpenGL pixel format");

        // WGL requires a current context to resolve its modern context factory.
        context_ = wglCreateContext(dc_);
        if (!context_ || !wglMakeCurrent(dc_, context_))
            throw std::runtime_error("WGL bootstrap context failed");
        const auto create = glProc<PFNWGLCREATECONTEXTATTRIBSARBPROC>("wglCreateContextAttribsARB");
        const int attrs[] = {WGL_CONTEXT_MAJOR_VERSION_ARB, 4, WGL_CONTEXT_MINOR_VERSION_ARB, 6,
                             WGL_CONTEXT_PROFILE_MASK_ARB, WGL_CONTEXT_CORE_PROFILE_BIT_ARB, 0};
        HGLRC core = create(dc_, nullptr, attrs);
        if (!core) throw std::runtime_error("The active GPU driver could not create OpenGL 4.6 Core");
        wglMakeCurrent(nullptr, nullptr);
        wglDeleteContext(context_);
        context_ = core;
        if (!wglMakeCurrent(dc_, context_)) throw std::runtime_error("Cannot activate OpenGL 4.6");
        GLint major{}, minor{}, profile{};
        glGetIntegerv(GL_MAJOR_VERSION, &major);
        glGetIntegerv(GL_MINOR_VERSION, &minor);
        glGetIntegerv(GL_CONTEXT_PROFILE_MASK, &profile);
        if (major < 4 || (major == 4 && minor < 6) || !(profile & GL_CONTEXT_CORE_PROFILE_BIT))
            throw std::runtime_error("GPU returned an incompatible context");
    } catch (...) {
        release();
        throw;
    }
}

void Surface::present() const {
    if (!SwapBuffers(dc_)) throw std::runtime_error("SwapBuffers failed");
}

void Surface::release() noexcept {
    if (context_) {
        if (wglGetCurrentContext() == context_) wglMakeCurrent(nullptr, nullptr);
        wglDeleteContext(context_);
    }
    if (dc_) ReleaseDC(window_, dc_);
    if (window_) DestroyWindow(window_);
    if (windowClass_) UnregisterClassW(MAKEINTATOM(windowClass_), instance_);
}
Surface::~Surface() { release(); }
}
