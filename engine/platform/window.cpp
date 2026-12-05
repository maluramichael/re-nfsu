#include "platform/window.h"

#include <stdexcept>

namespace nfsu {
namespace {
constexpr char kClassName[] = "nfsu_window";
}

Window::Window(const std::string& title, int width, int height) {
    HINSTANCE inst = GetModuleHandleA(nullptr);
    WNDCLASSEXA wc = {};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = &Window::window_proc;
    wc.hInstance = inst;
    wc.hIcon = LoadIconA(inst, MAKEINTRESOURCEA(1));  // app/nfsu.rc, fehlt in nfsu_test und nfsu_validate (dann NULL)
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = kClassName;
    RegisterClassExA(&wc);  // schlägt beim zweiten Fenster fehl, die Klasse besteht dann schon

    const DWORD style = WS_OVERLAPPEDWINDOW;
    RECT r = {0, 0, width, height};
    AdjustWindowRect(&r, style, FALSE);
    hwnd_ = CreateWindowExA(0, kClassName, title.c_str(), style, CW_USEDEFAULT, CW_USEDEFAULT, r.right - r.left,
                            r.bottom - r.top, nullptr, nullptr, inst, this);
    if (!hwnd_) throw std::runtime_error("CreateWindowEx fehlgeschlagen");
    width_ = width;
    height_ = height;
    ShowWindow(hwnd_, SW_SHOW);
    UpdateWindow(hwnd_);
}

Window::~Window() {
    if (hwnd_) DestroyWindow(hwnd_);
}

bool Window::pump_messages() {
    MSG msg;
    while (PeekMessageA(&msg, nullptr, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT) closed_ = true;
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    return !closed_;
}

bool Window::take_resized() {
    const bool r = resized_;
    resized_ = false;
    return r;
}

LRESULT CALLBACK Window::window_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE) {
        // Handle sofort merken: CreateWindowEx kehrt erst nach WM_NCCREATE/WM_CREATE zurück,
        // DefWindowProc braucht es aber schon hier (sonst scheitert die Erzeugung).
        auto* cs = reinterpret_cast<CREATESTRUCTA*>(lp);
        auto* created = static_cast<Window*>(cs->lpCreateParams);
        created->hwnd_ = hwnd;
        SetWindowLongPtrA(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(created));
    }
    auto* self = reinterpret_cast<Window*>(GetWindowLongPtrA(hwnd, GWLP_USERDATA));
    if (self) return self->handle_message(msg, wp, lp);
    return DefWindowProcA(hwnd, msg, wp, lp);
}

LRESULT Window::handle_message(UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_KEYDOWN:
        case WM_SYSKEYDOWN:
            keys_[wp & 0xff] = true;
            if (wp == VK_ESCAPE && escape_closes_) PostMessageA(hwnd_, WM_CLOSE, 0, 0);
            return 0;
        case WM_KEYUP:
        case WM_SYSKEYUP:
            keys_[wp & 0xff] = false;
            return 0;
        case WM_SIZE:
            if (wp != SIZE_MINIMIZED && LOWORD(lp) > 0 && HIWORD(lp) > 0) {
                width_ = LOWORD(lp);
                height_ = HIWORD(lp);
                resized_ = true;
            }
            return 0;
        case WM_CLOSE:
            DestroyWindow(hwnd_);
            return 0;
        case WM_DESTROY:
            hwnd_ = nullptr;
            closed_ = true;
            PostQuitMessage(0);
            return 0;
        default:
            return DefWindowProcA(hwnd_, msg, wp, lp);
    }
}

}  // namespace nfsu
