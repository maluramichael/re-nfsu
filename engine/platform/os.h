#pragma once
// Grundtypen des Betriebssystems für Fenster, Eingabe und Ton. Unter Windows sind es die Win32-Typen (windows.h), auf
// macOS (SDL2 über anvil::sdl) kleine Gegenstücke mit denselben Namen und Werten: RECT und die VK_*-Codes stammen aus
// re/vk.h (anvil). Der Code der Modi, Ansichten und des Spiels bleibt so für beide Plattformen derselbe, Plattformcode
// steht nur in den Paaren *_win32 / *_posix (core/file, audio/mapped_file) und platform/window.cpp / window_sdl.cpp.
// Aufbau wie re-silver engine/platform/os.h (#3825), dort Referenz.
#ifdef _WIN32
#include <windows.h>
#else
#include <strings.h>
#include <unistd.h>

#include <cstdint>

#include "re/vk.h"

using DWORD = uint32_t;
using BOOL = int;
using BYTE = uint8_t;
using WORD = uint16_t;
using LONG = int32_t;
using UINT = unsigned int;

using RECT = re::Rect;  // left, top, right, bottom

inline DWORD GetCurrentProcessId() {
    return static_cast<DWORD>(getpid());
}

// Groß-/Kleinschreibung ignorierender Vergleich, so heißt er in der MSVC-CRT.
inline int _stricmp(const char* a, const char* b) {
    return strcasecmp(a, b);
}

// Fensterkennung für Ton und Prüfungen. Unter SDL ein SDL_Window*.
using HWND = void*;

// Virtual-Key-Codes wie unter Windows: das Spiel indiziert gehaltene Tasten damit (Buchstaben und Ziffern sind ihre
// ASCII-Großbuchstaben). Die Werte kommen aus re/vk.h, anvil bildet die SDL-Tasten darauf ab (re::sdl::vk_from_key).
enum : int {
    VK_LBUTTON = 0x01,
    VK_RBUTTON = 0x02,
    VK_CANCEL = 0x03,
    VK_MBUTTON = 0x04,
    VK_XBUTTON1 = 0x05,
    VK_XBUTTON2 = 0x06,
    VK_BACK = re::kVkBack,
    VK_TAB = re::kVkTab,
    VK_RETURN = re::kVkReturn,
    VK_SHIFT = re::kVkShift,
    VK_CONTROL = re::kVkControl,
    VK_MENU = re::kVkMenu,
    VK_CAPITAL = 0x14,
    VK_ESCAPE = re::kVkEscape,
    VK_SPACE = re::kVkSpace,
    VK_PRIOR = re::kVkPrior,
    VK_NEXT = re::kVkNext,
    VK_END = re::kVkEnd,
    VK_HOME = re::kVkHome,
    VK_LEFT = re::kVkLeft,
    VK_UP = re::kVkUp,
    VK_RIGHT = re::kVkRight,
    VK_DOWN = re::kVkDown,
    VK_INSERT = re::kVkInsert,
    VK_DELETE = re::kVkDelete,
    VK_LWIN = 0x5B,
    VK_RWIN = 0x5C,
    VK_APPS = 0x5D,
    VK_NUMPAD0 = 0x60,
    VK_NUMPAD4 = 0x64,
    VK_NUMPAD5 = 0x65,
    VK_NUMPAD6 = 0x66,
    VK_NUMPAD8 = 0x68,
    VK_NUMPAD9 = 0x69,
    VK_MULTIPLY = 0x6A,
    VK_ADD = 0x6B,
    VK_SUBTRACT = 0x6D,
    VK_DECIMAL = 0x6E,
    VK_DIVIDE = 0x6F,
    VK_F24 = 0x87,
    VK_LMENU = 0xA4,
    VK_RMENU = 0xA5,
    VK_F1 = re::kVkF1,
    VK_F2 = re::kVkF2,
    VK_F3 = re::kVkF3,
    VK_F4 = re::kVkF4,
    VK_F5 = re::kVkF5,
    VK_F6 = re::kVkF6,
    VK_F7 = re::kVkF7,
    VK_F8 = re::kVkF8,
    VK_F9 = re::kVkF9,
    VK_F10 = re::kVkF10,
    VK_F11 = re::kVkF11,
    VK_F12 = re::kVkF12,
    VK_OEM_1 = re::kVkOem1,
    VK_OEM_PLUS = re::kVkOemPlus,
    VK_OEM_COMMA = re::kVkOemComma,
    VK_OEM_MINUS = re::kVkOemMinus,
    VK_OEM_PERIOD = re::kVkOemPeriod,
    VK_OEM_2 = re::kVkOem2,
    VK_OEM_3 = re::kVkOem3,
    VK_OEM_4 = re::kVkOem4,
    VK_OEM_5 = re::kVkOem5,
    VK_OEM_6 = re::kVkOem6,
    VK_OEM_7 = re::kVkOem7,
};
#endif
