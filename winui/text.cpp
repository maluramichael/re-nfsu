#include "winui/text.h"

namespace nfsu::winui {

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
