#include "platform/window.h"

#include <algorithm>
#include <stdexcept>

#include "core/background.h"

namespace nfsu {
namespace {
constexpr char kClassName[] = "nfsu_window";
constexpr DWORD kWindowedStyle = WS_OVERLAPPEDWINDOW;

// Ohne DPI-Kennung skaliert Windows ab Vista das Fenster als Bitmap (unscharf) und meldet eine kleinere
// Monitorgröße. SetProcessDPIAware gibt es erst ab Vista: über GetProcAddress, damit die Exe auf XP startet.
void enable_dpi_awareness_once() {
    static bool done = false;
    if (done) return;
    done = true;
    HMODULE user = GetModuleHandleA("user32.dll");
    if (!user) return;
    using Fn = BOOL(WINAPI*)();
    // NOLINTNEXTLINE(bugprone-casting-through-void): Umweg über void* für GetProcAddress, sonst C4191
    auto fn = reinterpret_cast<Fn>(reinterpret_cast<void*>(GetProcAddress(user, "SetProcessDPIAware")));
    if (fn) fn();
}

RECT monitor_rect(HWND hwnd, bool work) {
    MONITORINFO mi = {};
    mi.cbSize = sizeof(mi);
    HMONITOR mon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
    if (mon && GetMonitorInfoA(mon, &mi)) return work ? mi.rcWork : mi.rcMonitor;
    RECT r = {0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
    return r;
}
}  // namespace

Window::Window(const std::string& title, int width, int height, bool visible) {
    enable_dpi_awareness_once();
    HINSTANCE inst = GetModuleHandleA(nullptr);
    WNDCLASSEXA wc = {};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = &Window::window_proc;
    wc.hInstance = inst;
    wc.hIcon = LoadIconA(inst, MAKEINTRESOURCEA(1));  // app/nfsu.rc, fehlt in nfsu_test und nfsu_validate (dann NULL)
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    wc.lpszClassName = kClassName;
    RegisterClassExA(&wc);  // schlägt beim zweiten Fenster fehl, die Klasse besteht dann schon

    RECT r = {0, 0, width, height};
    AdjustWindowRect(&r, kWindowedStyle, FALSE);
    // Hintergrundmodus: schon außerhalb aller Bildschirme anlegen (am selben Rechner wird nebenher gearbeitet).
    const int pos = background_mode() ? re::kBackgroundPos : CW_USEDEFAULT;
    hwnd_ = CreateWindowExA(0, kClassName, title.c_str(), kWindowedStyle, pos, pos, r.right - r.left, r.bottom - r.top,
                            nullptr, nullptr, inst, this);
    if (!hwnd_) throw std::runtime_error("CreateWindowEx fehlgeschlagen");
    width_ = width;
    height_ = height;
    if (!visible) {
        // unsichtbar: nie gezeigt (Tests)
    } else if (background_mode()) {
        offscreen_ = true;
        // Nicht ShowWindow: das erste eines Prozesses nimmt Windows aus der Startangabe des Aufrufers, das Fenster
        // blitzte sonst auf (re-playbook HANDBUCH.md Abschnitt 18). D3D9 zeichnet auch dort, -shot liest das Bild.
        SetWindowPos(hwnd_, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    } else {
        ShowWindow(hwnd_, SW_SHOW);
    }
    UpdateWindow(hwnd_);
    RECT cr;
    if (GetClientRect(hwnd_, &cr) && cr.right > 0 && cr.bottom > 0) {
        width_ = cr.right;
        height_ = cr.bottom;
    }
    resized_ = false;
}

Window::~Window() {
    if (captured_) ClipCursor(nullptr);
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

bool Window::take_fullscreen_toggle() {
    const bool r = toggle_requested_;
    toggle_requested_ = false;
    return r;
}

void Window::place(DWORD style, int x, int y, int w, int h) {
    if (IsWindowVisible(hwnd_)) style |= WS_VISIBLE;
    if (background_mode() && IsWindowVisible(hwnd_) && !revealed_) x = y = re::kBackgroundPos;  // bleibt außerhalb
    if (IsIconic(hwnd_) && !background_mode()) ShowWindow(hwnd_, SW_RESTORE);
    SetWindowLongA(hwnd_, GWL_STYLE, LONG(style));
    // HWND_NOTOPMOST: Direct3D 9 setzt im exklusiven Modus "immer oben", das muss beim Zurückschalten weg.
    // Im Hintergrundmodus bleibt das Fenster hinten.
    SetWindowPos(hwnd_, background_mode() && !revealed_ ? HWND_BOTTOM : HWND_NOTOPMOST, x, y, w, h,
                 SWP_FRAMECHANGED | SWP_NOACTIVATE);
    RECT cr;
    if (GetClientRect(hwnd_, &cr) && cr.right > 0 && cr.bottom > 0 && (cr.right != width_ || cr.bottom != height_)) {
        width_ = cr.right;
        height_ = cr.bottom;
        resized_ = true;
    }
    update_capture();
}

void Window::set_windowed(int client_width, int client_height) {
    RECT rc = {0, 0, client_width, client_height};
    AdjustWindowRect(&rc, kWindowedStyle, FALSE);
    const int w = rc.right - rc.left, h = rc.bottom - rc.top;
    const RECT work = monitor_rect(hwnd_, true);
    // Mittig auf der Arbeitsfläche; größer als sie: Titelleiste bleibt oben links erreichbar.
    const int mw = work.right - work.left, mh = work.bottom - work.top;
    place(kWindowedStyle, work.left + (w < mw ? (mw - w) / 2 : 0), work.top + (h < mh ? (mh - h) / 2 : 0), w, h);
}

void Window::set_borderless() {
    const RECT m = monitor_rect(hwnd_, false);
    place(WS_POPUP, m.left, m.top, m.right - m.left, m.bottom - m.top);
}

void Window::set_popup(int w, int h) {
    place(WS_POPUP, 0, 0, w, h);
}

// Im Hintergrundmodus wird immer gezeichnet, auch wenn etwas das Fenster verkleinert hat.
bool Window::minimized() const {
    return IsIconic(hwnd_) != FALSE && !background_mode();
}

void Window::work_area(int& w, int& h) const {
    const RECT r = monitor_rect(hwnd_, true);
    w = r.right - r.left;
    h = r.bottom - r.top;
}

void Window::monitor_size(int& w, int& h) const {
    const RECT r = monitor_rect(hwnd_, false);
    w = r.right - r.left;
    h = r.bottom - r.top;
}

void Window::frame_size(int& w, int& h) {
    RECT r = {0, 0, 100, 100};
    AdjustWindowRect(&r, kWindowedStyle, FALSE);
    w = r.right - r.left - 100;
    h = r.bottom - r.top - 100;
}

void Window::primary_work_area(int& w, int& h) {
    RECT work = {0, 0, 1024, 768};
    SystemParametersInfoA(SPI_GETWORKAREA, 0, &work, 0);
    w = work.right - work.left;
    h = work.bottom - work.top;
}

void Window::set_mouse_capture(bool want) {
    want_capture_ = want;
    update_capture();
}

bool Window::capture_decision(bool want, bool background, bool foreground, bool minimized, bool moving) {
    return want && !background && foreground && !minimized && !moving;
}

RECT Window::client_screen_rect() const {
    RECT r = {0, 0, 0, 0};
    if (!hwnd_) return r;
    GetClientRect(hwnd_, &r);
    POINT tl = {r.left, r.top}, br = {r.right, r.bottom};
    ClientToScreen(hwnd_, &tl);
    ClientToScreen(hwnd_, &br);
    return {tl.x, tl.y, br.x, br.y};
}

void Window::update_capture() {
    const bool active = hwnd_ && capture_decision(want_capture_, background_mode(), GetForegroundWindow() == hwnd_,
                                                  IsIconic(hwnd_) != FALSE, moving_);
    if (active) {
        const RECT clip = client_screen_rect();
        ClipCursor(&clip);  // je Bild neu: andere Programme und Windows selbst setzen die Grenze zurück
        if (!captured_) SetCursor(nullptr);
        captured_ = true;
    } else if (captured_) {
        ClipCursor(nullptr);
        SetCursor(LoadCursor(nullptr, IDC_ARROW));
        captured_ = false;
    }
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

bool Window::real_mouse_counts() const {
    return !background_mode() && !spectator_ && !ignore_mouse_;
}

void Window::mouse_at(int x, int y) {
    // Windows reports a move also when something else changed under a resting pointer.
    if (!mouse_.inside || x != mouse_.x || y != mouse_.y) mouse_.moved = true;
    mouse_.x = x;
    mouse_.y = y;
    mouse_.inside = x >= 0 && y >= 0 && x < width_ && y < height_;
}

void Window::mouse_gone() {
    mouse_.inside = mouse_.moved = mouse_.clicked = false;
}

void Window::inject_mouse(int x, int y, bool click) {
    mouse_at(x, y);
    if (click) mouse_.clicked = true;
}

void Window::set_own_pointer(bool on) {
    if (on == own_pointer_) return;
    own_pointer_ = on;
    // WM_SETCURSOR only comes with the next movement.
    if (mouse_.inside && !captured_ && !background_mode())
        SetCursor(on ? nullptr : LoadCursor(nullptr, IDC_ARROW));
}

void Window::inject_key(int vk, bool down) {
    injected_ = true;
    handle_message(down ? WM_KEYDOWN : WM_KEYUP, WPARAM(vk), 0);
    injected_ = false;
}

void Window::inject_char(char c) {
    injected_ = true;
    handle_message(WM_CHAR, WPARAM(static_cast<unsigned char>(c)), 0);
    injected_ = false;
}

void Window::set_title(const std::string& title) {
    SetWindowTextA(hwnd_, title.c_str());
}

void Window::show_tile(int x, int y, int w, int h) {
    SetWindowPos(hwnd_, HWND_TOP, x, y, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW | SWP_FRAMECHANGED);
    RECT cr;
    if (GetClientRect(hwnd_, &cr) && cr.right > 0 && cr.bottom > 0 && (cr.right != width_ || cr.bottom != height_)) {
        width_ = cr.right;
        height_ = cr.bottom;
        resized_ = true;
    }
}

void Window::release_key(int vk) {
    // Nur was dieses Fenster auch als gedrückt gesehen hat (nicht die Eingabetaste von Alt+Enter).
    if (keys_[vk] && !stale_[vk]) released_[vk] = true;
    keys_[vk] = stale_[vk] = false;
}

bool Window::take_release(int virtual_key) {
    const bool r = released_[virtual_key & 0xff];
    released_[virtual_key & 0xff] = false;
    return r;
}

void Window::forget_releases() {
    for (int i = 0; i < 256; ++i) {
        released_[i] = false;
        stale_[i] = keys_[i];
    }
}

bool Window::is_taskbar_click(UINT msg, WPARAM wp) {
    return (msg == WM_ACTIVATE && LOWORD(wp) != WA_INACTIVE) ||
           (msg == WM_SYSCOMMAND && ((wp & 0xFFF0) == SC_MINIMIZE || (wp & 0xFFF0) == SC_RESTORE));
}

// Hintergrundfenster mittig auf die Arbeitsfläche des Hauptbildschirms holen (show) oder wieder hinaus, jeweils ohne
// den Fokus zu nehmen.
void Window::reveal(bool show) {
    revealed_ = show;
    offscreen_ = !show;
    int x = re::kBackgroundPos, y = re::kBackgroundPos;
    RECT area = {}, outer = {};
    if (show && SystemParametersInfoA(SPI_GETWORKAREA, 0, &area, 0) && GetWindowRect(hwnd_, &outer)) {
        x = (std::max)(area.left, area.left + (area.right - area.left - (outer.right - outer.left)) / 2);
        y = (std::max)(area.top, area.top + (area.bottom - area.top - (outer.bottom - outer.top)) / 2);
    }
    SetWindowPos(hwnd_, show ? HWND_TOP : HWND_BOTTOM, x, y, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
}

LRESULT Window::handle_message(UINT msg, WPARAM wp, LPARAM lp) {
    if (offscreen_ && is_taskbar_click(msg, wp)) {
        reveal(true);
        return 0;
    }
    if (revealed_ && msg == WM_CLOSE) {
        reveal(false);
        return 0;
    }
    const bool input = (msg >= WM_KEYFIRST && msg <= WM_KEYLAST) || (msg >= WM_LBUTTONDOWN && msg <= WM_RBUTTONDBLCLK);
    if (spectator_ && input && !injected_) {
        if (msg == WM_KEYDOWN && wp == VK_ESCAPE) PostMessageA(hwnd_, WM_CLOSE, 0, 0);
        if (!(msg == WM_SYSKEYDOWN && wp == VK_F4)) return 0;  // Alt+F4 schließt weiter
    }
    switch (msg) {
        case WM_SYSKEYDOWN:
            // Alt+Enter (Bit 29: Alt gedrückt, Bit 30: Wiederholung): umschalten, nicht als Eingabetaste melden
            // (das Menü nähme es sonst als Bestätigen) und nicht an DefWindowProc (Menümodus, Warnton).
            if (wp == VK_RETURN && (lp & (1 << 29))) {
                if (!(lp & (1 << 30))) toggle_requested_ = true;
                return 0;
            }
            if (wp == VK_F4 && (lp & (1 << 29))) break;  // Alt+F4 schließt weiter über DefWindowProc
            keys_[wp & 0xff] = true;
            return 0;
        case WM_KEYDOWN:
            keys_[wp & 0xff] = true;
            if (wp == VK_ESCAPE && escape_closes_) PostMessageA(hwnd_, WM_CLOSE, 0, 0);
            return 0;
        case WM_KEYUP:
        case WM_SYSKEYUP:
            release_key(int(wp & 0xff));
            return 0;
        case WM_MOUSEMOVE:
            if (!real_mouse_counts()) return 0;
            mouse_at(short(LOWORD(lp)), short(HIWORD(lp)));
            if (!tracking_) {
                TRACKMOUSEEVENT track = {sizeof(track), TME_LEAVE, hwnd_, 0};
                tracking_ = TrackMouseEvent(&track) != FALSE;
            }
            return 0;
        case WM_MOUSELEAVE:
            tracking_ = false;
            if (real_mouse_counts()) mouse_gone();
            return 0;
        case WM_LBUTTONDOWN:
        case WM_LBUTTONDBLCLK:
            if (real_mouse_counts()) {
                mouse_at(short(LOWORD(lp)), short(HIWORD(lp)));
                mouse_.clicked = true;
            }
            keys_[VK_LBUTTON] = true;
            return 0;
        case WM_RBUTTONDOWN:
        case WM_RBUTTONDBLCLK:
            keys_[VK_RBUTTON] = true;
            return 0;
        case WM_LBUTTONUP:
            release_key(VK_LBUTTON);
            return 0;
        case WM_RBUTTONUP:
            release_key(VK_RBUTTON);
            return 0;
        case WM_CHAR:
            if (chars_.size() >= 64) chars_.erase(0, 1);
            chars_ += static_cast<char>(wp);
            return 0;
        case WM_SYSCHAR:
            if (wp == VK_RETURN) return 0;  // kein Warnton bei Alt+Enter
            break;
        case WM_SETCURSOR:
            // Eingefangen: in der Zeichenfläche kein Zeiger (statt ShowCursor, dessen Zähler sich verzählen kann).
            if ((captured_ || own_pointer_) && LOWORD(lp) == HTCLIENT) {
                SetCursor(nullptr);
                return TRUE;
            }
            break;
        case WM_ENTERSIZEMOVE:
        case WM_EXITSIZEMOVE:
            moving_ = msg == WM_ENTERSIZEMOVE;  // beim Ziehen frei, danach neu einfangen
            update_capture();
            break;
        case WM_ACTIVATE:
        case WM_MOVE:
            update_capture();  // Alt-Tab gibt frei, Rückkehr und Verschieben fangen neu ein
            break;
        case WM_KILLFOCUS:
            // Tasten nicht festhalten, deren Loslassen ein anderes Fenster bekommt (Alt nach Alt-Tab).
            for (bool& k : keys_) k = false;
            for (bool& k : stale_) k = false;
            mouse_gone();
            update_capture();
            break;
        case WM_SIZE:
            if (wp != SIZE_MINIMIZED && LOWORD(lp) > 0 && HIWORD(lp) > 0) {
                if (LOWORD(lp) != width_ || HIWORD(lp) != height_) resized_ = true;
                width_ = LOWORD(lp);
                height_ = HIWORD(lp);
            }
            update_capture();
            return 0;
        case WM_CLOSE:
            DestroyWindow(hwnd_);
            return 0;
        case WM_DESTROY:
            if (captured_) ClipCursor(nullptr);
            captured_ = false;
            hwnd_ = nullptr;
            closed_ = true;
            PostQuitMessage(0);
            return 0;
        default:
            break;
    }
    return DefWindowProcA(hwnd_, msg, wp, lp);
}

}  // namespace nfsu
