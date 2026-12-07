#include "winui/text.h"

namespace nfsu::winui {

std::wstring widen(const std::string& s, UINT codepage) {
    if (s.empty()) return std::wstring();
    const int n = MultiByteToWideChar(codepage, 0, s.data(), int(s.size()), nullptr, 0);
    std::wstring w(size_t(n), L'\0');
    MultiByteToWideChar(codepage, 0, s.data(), int(s.size()), &w[0], n);
    return w;
}

std::wstring from_utf8(const std::string& s) {
    return widen(s, CP_UTF8);
}

bool to_ansi(const std::wstring& w, std::string& out) {
    out.clear();
    if (w.empty()) return true;
    BOOL lossy = FALSE;
    const int n =
        WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, w.data(), int(w.size()), nullptr, 0, nullptr, &lossy);
    out.assign(size_t(n), '\0');
    WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, w.data(), int(w.size()), &out[0], n, nullptr, &lossy);
    return !lossy;
}

std::wstring trimmed(std::wstring s) {
    while (!s.empty() && (s.back() == L' ' || s.back() == L'"')) s.pop_back();
    while (!s.empty() && (s.front() == L' ' || s.front() == L'"')) s.erase(0, 1);
    return s;
}

std::wstring window_text(HWND control) {
    const int n = GetWindowTextLengthW(control);
    std::wstring s(size_t(n) + 1, L'\0');
    s.resize(size_t(GetWindowTextW(control, &s[0], n + 1)));
    return s;
}

std::wstring item_text(HWND dlg, int id) {
    return window_text(GetDlgItem(dlg, id));
}

}  // namespace nfsu::winui
