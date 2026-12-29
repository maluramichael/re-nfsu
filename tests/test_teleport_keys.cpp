// The teleporter in the real program: nfsu.exe in its own folder, hidden, driven by key messages as Windows sends them
// (F10 is a system key). Without cheats the menu has no Teleporter tab. With them it jumps from the main menu and from
// a race, and the player's save stays as it was.
#include "platform/os.h"

#include <chrono>
#include <cstdio>
#include <stdexcept>
#include <string>

#include "check.h"
#include "core/file.h"
#include "game/career.h"
#include "gfx/device.h"
#include "temp_folder.h"
#include "wait_limits.h"

namespace nfsu::test {
namespace {

constexpr DWORD kStepMs = 100;   // poll of the log
constexpr DWORD kHoldMs = 2000;  // a key that is held, not pressed
enum class Cheats { Off, On };

class Game {
public:
    // Cheats::On switches the teleporter on (NFSU_MENU_TEST, app/main.cpp).
    Game(const TempFolder& folder, const std::string& arguments, Cheats cheats) : log_(folder.file("nfsu.log")) {
        const std::string exe = folder.file("nfsu.exe");
        CopyFileA(NFSU_APP_EXE, exe.c_str(), FALSE);
        // The log of an earlier game in this folder would answer the first waits before this one has a window.
        DeleteFileA(log_.c_str());
        std::string line = "\"" + exe + "\" " + arguments;
        STARTUPINFOA si = {sizeof(si)};
        SetEnvironmentVariableA("NFSU_MENU_TEST", cheats == Cheats::On ? "cheats" : "1");
        if (!CreateProcessA(nullptr, line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si,
                            &process_))
            process_ = {};
        SetEnvironmentVariableA("NFSU_MENU_TEST", nullptr);
    }
    ~Game() {
        if (!process_.hProcess) return;
        if (running()) TerminateProcess(process_.hProcess, 1);
        WaitForSingleObject(process_.hProcess, 5000);
        CloseHandle(process_.hThread);
        CloseHandle(process_.hProcess);
    }
    Game(const Game&) = delete;
    Game& operator=(const Game&) = delete;
    Game(Game&&) = delete;
    Game& operator=(Game&&) = delete;

    bool running() const { return process_.hProcess && WaitForSingleObject(process_.hProcess, 0) == WAIT_TIMEOUT; }
    std::string log() const { return read_text_file(log_).value_or(std::string()); }

    // Waits for text in the log, behind what an earlier call has already matched.
    bool wait(const std::string& text) {
        using Clock = std::chrono::steady_clock;
        const Clock::time_point start = Clock::now();
        Clock::time_point grown = start;
        size_t size = 0;
        while (Clock::now() - start < kLongestWait && Clock::now() - grown < kQuietLimit) {
            const std::string now = log();
            const size_t at = now.find(text, seen_);
            if (at != std::string::npos) {
                seen_ = at + text.size();
                return true;
            }
            if (!running()) return false;
            if (now.size() != size) size = now.size(), grown = Clock::now();
            Sleep(kStepMs);
        }
        return false;
    }

    void down(int vk) const { send(vk == VK_F10 ? WM_SYSKEYDOWN : WM_KEYDOWN, vk); }
    void up(int vk) const { send(vk == VK_F10 ? WM_SYSKEYUP : WM_KEYUP, vk); }
    // Down and up at once: the window shows the game every press for a frame, also when it is slow.
    void press(int vk, int times = 1) const {
        for (int i = 0; i < times; ++i) down(vk), up(vk);
    }

private:
    struct Search {
        DWORD process;
        HWND window;
    };
    static BOOL CALLBACK match(HWND window, LPARAM param) {
        auto* search = reinterpret_cast<Search*>(param);
        DWORD process = 0;
        GetWindowThreadProcessId(window, &process);
        char name[64] = {};
        GetClassNameA(window, name, sizeof(name));  // not the title: a race renames the window
        if (process != search->process || std::string(name) != "nfsu_window") return TRUE;
        search->window = window;
        return FALSE;
    }
    void send(UINT message, int vk) const {
        Search search{process_.dwProcessId, nullptr};
        EnumWindows(match, reinterpret_cast<LPARAM>(&search));
        const bool release = message == WM_KEYUP || message == WM_SYSKEYUP;
        if (search.window) PostMessageA(search.window, message, WPARAM(vk), release ? LPARAM(0xC0000001u) : LPARAM(1));
    }

    std::string log_;
    PROCESS_INFORMATION process_ = {};
    size_t seen_ = 0;
};

// Ends the case at the first missing line, the steps after it would only wait in vain.
void need(Game& game, const std::string& text, const std::string& what) {
    const bool found = game.wait(text);
    check(found, what);
    if (!found) std::puts(game.log().c_str());
    if (!found) throw std::runtime_error(what + ": \"" + text + "\" is not in the log");
}

void need_race(Game& game, const std::string& jump, const std::string& what) {
    need(game, jump, what);
    need(game, "Rennen: Countdown", what);  // the race is drawn and takes keys
}

// The main menu, then F10 and one tab to the left: the last tab of the menu.
void open_last_tab(Game& game) {
    const bool there = game.wait("Menü: Hauptmenü geladen");
    if (!there && game.log().find("CreateDevice fehlgeschlagen") != std::string::npos)
        throw NoDeviceError("nfsu got no device");
    check(there, "the main menu is there");
    game.press(VK_F10);
    need(game, "Menu: Interface / ", "F10 as a system key opens the menu");
    game.press(VK_PRIOR);
}

// From the main menu to a race on the first track, from there into a career event, and out to the main menu again.
void jump_around(Game& game) {
    open_last_tab(game);
    need(game, "Menu: Teleporter / After the jump = As carried", "the Teleporter tab is the last one");
    game.press(VK_DOWN, 5);
    need(game, "Menu: Teleporter / Start on the track", "row of the track jump");
    game.press(VK_RETURN);
    need_race(game, "Teleporter: track", "jump from the main menu into a race");

    game.down(VK_F10);
    need(game, "Menu: Teleporter / Start on the track", "F10 in the race opens the menu");
    game.up(VK_F10);
    game.press(VK_UP, 5);
    game.press(VK_LEFT);
    need(game, "After the jump = Everything", "what the player has after the jump");
    game.press(VK_DOWN, 2);
    need(game, "Menu: Teleporter / Start the event", "row of the event jump");
    game.press(VK_RETURN);
    need_race(game, "Teleporter: career event", "jump from a race into a career event");

    // The menu key that closes the menu does nothing below, also while it is held.
    game.press(VK_F10);
    game.down(VK_F10);
    Sleep(kHoldMs);
    game.up(VK_F10);
    game.press(VK_F10);
    game.press(VK_DOWN, 3);
    need(game, "Menu: Teleporter / Start on the track", "the menu is still on its row");
    check(game.log().find("Rennen: Pause") == std::string::npos, "closing does not pause the race");
    game.press(VK_RETURN);
    need_race(game, "Teleporter: track", "jump from a career race onto a track");
    game.press(VK_BACK);  // leave the race
    need(game, "Teleporter: back to the player's career", "the menu has the player's own career again");
    need(game, "Menü: Hauptmenü geladen", "back in the main menu");
}

}  // namespace

NFSU_TEST_DATA(teleport_keys_in_the_program) {
    const TempFolder folder("nfsu_teleport");
    const ChunkFile frontb = ChunkFile::load(path_join(game_dir, "FrontEnd\\FrontB.lzc"));
    Career career(load_career_events(frontb), load_upgrade_prices(frontb));
    career.new_game("GOLF", 1, 1000);
    folder.write("career.txt", career.save());
    const std::string arguments = "-data \"" + game_dir + "\" -career \"" + folder.file("career.txt") +
                                  "\" -background -mute -quit " + std::to_string(kLongestWait.count());
    {
        Game game(folder, arguments, Cheats::Off);
        open_last_tab(game);
        need(game, "Menu: Saves / ", "without cheats there is no Teleporter tab");
    }
    Game game(folder, arguments, Cheats::On);
    jump_around(game);
    check(folder.read("career.txt") == career.save(), "no jump writes the player's save");
}

}  // namespace nfsu::test
