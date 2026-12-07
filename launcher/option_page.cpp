#include "option_page.h"

#include <sstream>
#include <vector>

#include "winui/text.h"

namespace nfsu::launcher {
namespace {

constexpr int kFirstId = 2000;  // Feld i von option_fields()
constexpr int kRowHeight = 17;  // Dialogeinheiten

bool is_binding(const OptionField& f) {
    return !*f.choices;
}

HWND add(HWND page, const wchar_t* window_class, const wchar_t* text, DWORD style, int x, int y, int w, int h, int id) {
    RECT r = {x, y, x + w, y + h};
    MapDialogRect(page, &r);
    const DWORD extended = lstrcmpW(window_class, L"EDIT") == 0 ? WS_EX_CLIENTEDGE : 0;
    HWND control = CreateWindowExW(extended, window_class, text, WS_CHILD | WS_VISIBLE | style, r.left, r.top,
                                   r.right - r.left, r.bottom - r.top, page, reinterpret_cast<HMENU>(INT_PTR(id)),
                                   GetModuleHandleW(nullptr), nullptr);
    SendMessageW(control, WM_SETFONT, WPARAM(SendMessageW(page, WM_GETFONT, 0, 0)), FALSE);
    return control;
}

HWND page_of(HWND sound_page, HWND controls_page, const OptionField& f) {
    return is_binding(f) ? controls_page : sound_page;
}

}  // namespace

void create_option_fields(HWND sound_page, HWND controls_page) {
    int sound_row = 0, control_row = 0;
    const std::vector<OptionField>& fields = option_fields();
    for (size_t i = 0; i < fields.size(); ++i) {
        const OptionField& f = fields[i];
        HWND page = page_of(sound_page, controls_page, f);
        const int y = 8 + kRowHeight * (is_binding(f) ? control_row++ : sound_row++);
        const int id = kFirstId + int(i);
        add(page, L"STATIC", winui::widen(f.label).c_str(), 0, 8, y + 2, 100, 10, -1);
        if (is_binding(f)) {
            add(page, L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL, 112, y, 232, 13, id);
            continue;
        }
        HWND combo = add(page, L"COMBOBOX", L"", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, 112, y, 90, 140, id);
        std::istringstream choices(f.choices);
        std::string choice;
        while (std::getline(choices, choice, '|'))
            SendMessageW(combo, CB_ADDSTRING, 0, LPARAM(winui::widen(choice).c_str()));
    }
    add(controls_page, L"STATIC",
        L"First key, second key, joystick input, e.g. \"Up, Num 8, Joy Y-\". \"None\" leaves a place empty.", 0, 8,
        12 + kRowHeight * control_row, 336, 20, -1);
}

void show_options(HWND sound_page, HWND controls_page, const GameOptions& options) {
    const std::vector<OptionField>& fields = option_fields();
    for (size_t i = 0; i < fields.size(); ++i) {
        const std::wstring value = winui::widen(option_value(options, fields[i].key));
        HWND page = page_of(sound_page, controls_page, fields[i]);
        if (is_binding(fields[i]))
            SetDlgItemTextW(page, kFirstId + int(i), value.c_str());
        else
            SendDlgItemMessageW(page, kFirstId + int(i), CB_SELECTSTRING, WPARAM(-1), LPARAM(value.c_str()));
    }
}

std::wstring read_options(HWND sound_page, HWND controls_page, GameOptions& options) {
    GameOptions result = options;
    const std::vector<OptionField>& fields = option_fields();
    for (size_t i = 0; i < fields.size(); ++i) {
        HWND page = page_of(sound_page, controls_page, fields[i]);
        const std::wstring wide = winui::trimmed(winui::item_text(page, kFirstId + int(i)));
        // Werte und Tastennamen sind ASCII; alles andere lehnt set_option ab.
        std::string value;
        for (const wchar_t c : wide) value += c < 128 ? static_cast<char>(c) : '?';
        // Eine nicht gewählte Auswahl (Wert aus der ini, der nicht in der Liste steht) bleibt, wie sie ist.
        if (value.empty() && !is_binding(fields[i])) continue;
        if (!set_option(result, fields[i].key, value))
            return winui::widen(fields[i].label) + L": \"" + wide + L"\" is not valid.";
    }
    options = result;
    return L"";
}

}  // namespace nfsu::launcher
