#pragma once
// The whole program, hidden, driven by key events as the system sends them to its window: messages on Windows
// (driven_game_win32.cpp), X11 events on Linux (driven_game_linux.cpp).
#include <memory>
#include <string>
#include <vector>

#include "temp_folder.h"

namespace nfsu::test {

enum class Cheats { Off, On };

class DrivenGame {
public:
    // Cheats::On switches the teleporter on (NFSU_MENU_TEST, app/main.cpp).
    DrivenGame(const TempFolder& folder, const std::vector<std::string>& arguments, Cheats cheats);
    ~DrivenGame();  // ends the program
    DrivenGame(const DrivenGame&) = delete;
    DrivenGame& operator=(const DrivenGame&) = delete;
    DrivenGame(DrivenGame&&) = delete;
    DrivenGame& operator=(DrivenGame&&) = delete;

    std::string log() const;
    // Waits for text in the log, behind what an earlier call has already matched.
    bool wait(const std::string& text);

    void down(int vk) const { send(vk, KeyState::Down); }
    void up(int vk) const { send(vk, KeyState::Up); }
    // Down and up at once: the window shows the game every press for a frame, also when it is slow.
    void press(int vk, int times = 1) const {
        for (int i = 0; i < times; ++i) down(vk), up(vk);
    }

private:
    struct Impl;
    enum class KeyState { Down, Up };
    bool running() const;
    void send(int vk, KeyState state) const;

    std::unique_ptr<Impl> impl_;
    std::string log_path_;
    size_t seen_ = 0;
};

}  // namespace nfsu::test
