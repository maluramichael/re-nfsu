#include "controls.h"

#include <vector>

#include "core/log.h"
#include "resource.h"
#include "validation/inventory.h"
#include "winui/text.h"

namespace nfsu::launcher {
namespace {

struct Binding {
    const char* name;  // Schalter aus engine_switches()
    int control;
};
const Binding kBindings[] = {
    {"mode", IDC_SW_MODE},
    {"track", IDC_SW_TRACK},
    {"car", IDC_SW_CAR},
    {"paint", IDC_SW_PAINT},
    {"rim", IDC_SW_RIM},
    {"event", IDC_SW_EVENT},
    {"laps", IDC_SW_LAPS},
    {"opponents", IDC_SW_OPPONENTS},
    {"difficulty", IDC_SW_DIFFICULTY},
    {"tune", IDC_SW_TUNE},
    {"traffic", IDC_SW_TRAFFIC},
    {"reverse", IDC_SW_REVERSE},
    {"autodrive", IDC_SW_AUTODRIVE},
    {"overcar", IDC_SW_OVERCAR},
    {"speed", IDC_SW_SPEED},
    {"mute", IDC_SW_MUTE},
    {"debug", IDC_SW_DEBUG},
    {"walls", IDC_SW_WALLS},
    {"cam", IDC_SW_CAM},
    {"keys", IDC_SW_KEYS},
    {"career", IDC_SW_CAREER},
    {"profiles", IDC_SW_PROFILES},
    {"background", IDC_SW_BACKGROUND},
    {"shot", IDC_SW_SHOT},
    {"shot-at", IDC_SW_SHOT_AT},
    {"quit", IDC_SW_QUIT},
    {"fixed-dt", IDC_SW_FIXED_DT},
    {"turbo", IDC_SW_TURBO},
    {"movie", IDC_SW_MOVIE},
    {"event-id", IDC_SW_EVENT_ID},
    {"autopilot", IDC_SW_AUTOPILOT},
    {"autopilot-from", IDC_SW_AUTOPILOT_FROM},
    {"autopilot-to", IDC_SW_AUTOPILOT_TO},
    {"showcase", IDC_SW_SHOWCASE},
    {"showcase-sound", IDC_SW_SHOWCASE_SOUND},
    {"showcase-hold", IDC_SW_SHOWCASE_HOLD},
    {"showcase-nomusic", IDC_SW_SHOWCASE_NOMUSIC},
    {"showcase-window", IDC_SW_SHOWCASE_WINDOW},
    {"showcase-speed", IDC_SW_SHOWCASE_SPEED},
    {"showcase-record", IDC_SW_SHOWCASE_RECORD},
};

// Beschriftung der Werte in den Auswahllisten (sonst der Wert selbst).
struct Label {
    const char* name;
    const char* value;
    const wchar_t* text;
};
const Label kLabels[] = {
    {"mode", "menu", L"Menu"},          {"mode", "race", L"Race"},        {"mode", "track", L"City viewer"},
    {"mode", "car", L"Car viewer"},     {"event", "circuit", L"Circuit"}, {"event", "sprint", L"Sprint"},
    {"event", "knockout", L"Knockout"}, {"event", "drag", L"Drag"},       {"event", "drift", L"Drift"},
    {"difficulty", "0", L"Easy"},       {"difficulty", "1", L"Medium"},   {"difficulty", "2", L"Hard"},
    {"traffic", "0", L"None"},          {"traffic", "1", L"Light"},       {"traffic", "2", L"Medium"},
    {"traffic", "3", L"Heavy"},
};

const wchar_t* const kDefaultEntry = L"(Default)";

int control_of(const char* name) {
    for (const Binding& b : kBindings)
        if (std::string(b.name) == name) return b.control;
    return 0;
}

std::vector<std::string> choices_of(const SwitchInfo& info) {
    std::vector<std::string> out(1);
    for (const char* p = info.choices; *p; ++p) {
        if (*p == '|')
            out.emplace_back();
        else
            out.back() += *p;
    }
    return out;
}

std::wstring label_of(const char* name, const std::string& value) {
    for (const Label& l : kLabels)
        if (std::string(l.name) == name && value == l.value) return l.text;
    return winui::widen(value);
}

void add_entry(HWND page, int id, const wchar_t* text) {
    SendDlgItemMessageW(page, id, CB_ADDSTRING, 0, LPARAM(text));
}

void select(HWND page, int id, int index) {
    SendDlgItemMessageW(page, id, CB_SETCURSEL, WPARAM(index), 0);
}

int selected(HWND page, int id) {
    return int(SendDlgItemMessageW(page, id, CB_GETCURSEL, 0, 0));
}

bool checked(HWND page, int id) {
    return IsDlgButtonChecked(page, id) == BST_CHECKED;
}

void check(HWND page, int id, bool on) {
    CheckDlgButton(page, id, on ? BST_CHECKED : BST_UNCHECKED);
}

}  // namespace

bool setup_controls(HWND, HWND video_page, HWND dev_page) {
    bool all = true;
    for (const SwitchInfo& info : engine_switches()) {
        const int id = control_of(info.name);
        if (!id || !GetDlgItem(dev_page, id)) {
            log_line("Launcher: -%s hat kein Bedienelement", info.name);
            all = false;
            continue;
        }
        if (info.kind != SwitchKind::Choice) continue;
        add_entry(dev_page, id, kDefaultEntry);
        for (const std::string& value : choices_of(info)) add_entry(dev_page, id, label_of(info.name, value).c_str());
        select(dev_page, id, 0);
    }
    for (const wchar_t* text : {L"Window", L"Borderless fullscreen", L"Exclusive fullscreen"})
        add_entry(video_page, IDC_WINDOW, text);
    for (const wchar_t* text : {L"Borderless fullscreen", L"Exclusive fullscreen"})
        add_entry(video_page, IDC_FULLSCREEN, text);
    for (const wchar_t* text : {L"Blurred", L"Black"}) add_entry(video_page, IDC_BORDERS, text);
    return all;
}

void fill_game_lists(HWND dev_page, const std::string& game_dir) {
    const std::wstring track = winui::item_text(dev_page, IDC_SW_TRACK), car = winui::item_text(dev_page, IDC_SW_CAR);
    SendDlgItemMessageW(dev_page, IDC_SW_TRACK, CB_RESETCONTENT, 0, 0);
    SendDlgItemMessageW(dev_page, IDC_SW_CAR, CB_RESETCONTENT, 0, 0);
    if (!game_dir.empty()) {
        for (const std::string& t : validation::find_tracks(game_dir))
            add_entry(dev_page, IDC_SW_TRACK, winui::widen(t).c_str());
        for (const std::string& c : validation::find_cars(game_dir))
            if (!validation::is_part_library(c)) add_entry(dev_page, IDC_SW_CAR, winui::widen(c).c_str());
    }
    SetDlgItemTextW(dev_page, IDC_SW_TRACK, track.c_str());  // CB_RESETCONTENT leert auch das Eingabefeld
    SetDlgItemTextW(dev_page, IDC_SW_CAR, car.c_str());
}

void show_switches(HWND dev_page, const SwitchValues& values) {
    for (const SwitchInfo& info : engine_switches()) {
        const int id = control_of(info.name);
        const auto it = values.find(info.name);
        const std::string value = it == values.end() ? std::string() : it->second;
        if (info.kind == SwitchKind::Flag) {
            check(dev_page, id, !value.empty());
        } else if (info.kind == SwitchKind::Choice) {
            const std::vector<std::string> list = choices_of(info);
            int index = 0;
            for (size_t i = 0; i < list.size(); ++i)
                if (list[i] == value) index = int(i) + 1;
            select(dev_page, id, index);
        } else {
            SetDlgItemTextW(dev_page, id, winui::widen(value).c_str());
        }
    }
}

SwitchValues read_switches(HWND dev_page) {
    SwitchValues values;
    for (const SwitchInfo& info : engine_switches()) {
        const int id = control_of(info.name);
        if (info.kind == SwitchKind::Flag) {
            if (checked(dev_page, id)) values[info.name] = "1";
        } else if (info.kind == SwitchKind::Choice) {
            const int index = selected(dev_page, id);
            const std::vector<std::string> list = choices_of(info);
            if (index > 0 && index <= int(list.size())) values[info.name] = list[size_t(index - 1)];
        } else {
            std::string text;
            winui::to_ansi(winui::item_text(dev_page, id), text);  // unpassende Zeichen werden '?'
            if (text.find_first_not_of(" \t") != std::string::npos) values[info.name] = text;
        }
    }
    return values;
}

void show_settings(HWND game_page, HWND video_page, const Settings& settings) {
    const DisplaySettings& d = settings.display;
    check(game_page, IDC_SKIP_INTRO, settings.skip_intro);
    check(game_page, IDC_TRAFFIC, settings.traffic);
    select(video_page, IDC_WINDOW, d.mode == WindowMode::Borderless ? 1 : d.mode == WindowMode::Exclusive ? 2 : 0);
    select(video_page, IDC_FULLSCREEN, d.fullscreen == WindowMode::Exclusive ? 1 : 0);
    SetDlgItemTextW(video_page, IDC_WIDTH, d.width > 0 ? std::to_wstring(d.width).c_str() : L"");
    SetDlgItemTextW(video_page, IDC_HEIGHT, d.height > 0 ? std::to_wstring(d.height).c_str() : L"");
    check(video_page, IDC_INTEGER, d.integer_scale);
    select(video_page, IDC_BORDERS, d.blur_borders ? 0 : 1);
    update_fullscreen_choice(video_page);
}

bool read_settings(HWND game_page, HWND video_page, Settings& settings) {
    Settings s = settings;
    DisplaySettings& d = s.display;
    std::string width, height;
    winui::to_ansi(winui::item_text(video_page, IDC_WIDTH), width);
    winui::to_ansi(winui::item_text(video_page, IDC_HEIGHT), height);
    if (!parse_window_size(width, height, d)) return false;
    const int mode = selected(video_page, IDC_WINDOW);
    d.mode = mode == 1 ? WindowMode::Borderless : mode == 2 ? WindowMode::Exclusive : WindowMode::Windowed;
    d.fullscreen = selected(video_page, IDC_FULLSCREEN) == 1 ? WindowMode::Exclusive : WindowMode::Borderless;
    if (d.mode != WindowMode::Windowed) d.fullscreen = d.mode;
    d.integer_scale = checked(video_page, IDC_INTEGER);
    d.blur_borders = selected(video_page, IDC_BORDERS) != 1;
    s.skip_intro = checked(game_page, IDC_SKIP_INTRO);
    s.traffic = checked(game_page, IDC_TRAFFIC);
    settings = s;
    return true;
}

void update_fullscreen_choice(HWND video_page) {
    const int mode = selected(video_page, IDC_WINDOW);
    if (mode > 0) select(video_page, IDC_FULLSCREEN, mode == 2 ? 1 : 0);
    EnableWindow(GetDlgItem(video_page, IDC_FULLSCREEN), mode <= 0);
}

}  // namespace nfsu::launcher
