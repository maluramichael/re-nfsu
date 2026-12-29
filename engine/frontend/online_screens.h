#pragma once
// PLAY ONLINE: hosting, the list of games, joining and the room where the players wait, on the packages of the original
// (docs/module-net.md "The menu"). Fills the pages and answers the keys. What it needs to know comes in as OnlineView,
// what it wants goes out as OnlineRequest: the network belongs to the app (app/online_play.h).
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "frontend/feng_player.h"
#include "frontend/language.h"
#include "frontend/menu_key.h"
#include "frontend/menu_mouse.h"
#include "frontend/screen.h"
#include "frontend/text_entry.h"
#include "frontend/track_table.h"

namespace nfsu::frontend {

struct OnlineRace {
    RaceMode mode = RaceMode::Circuit;
    int track = 0;
    bool reverse = false;
    int laps = 2;
};

struct OnlineGame {
    uint64_t key = 0;  // of the app, stays the same while the game is in the list
    std::string name;
    RaceMode mode = RaceMode::Circuit;
    int players = 1, max_players = 4;
    bool lan = false;
    // Set if the host runs another version, so nobody can join: its version as text, empty if it sends none.
    std::optional<std::string> other_version{};  // NOLINT(readability-redundant-member-init)
};

struct OnlinePlayer {
    std::string name, car;
    int reputation = 0;
    std::optional<int> latency_ms;  // there and back, empty: not measured yet or the host itself
};

struct OnlineRoom {
    bool host = false;
    std::vector<OnlinePlayer> players;  // empty while we connect
    std::optional<OnlineRace> race;
};

struct OnlineView {
    bool lobby_down = false;
    std::string version;  // our own
    int reputation = 0;
    std::vector<OnlineGame> games;
    std::optional<OnlineRoom> room;
};

struct OnlineRequest {
    enum class Kind { Host, Join, JoinAddress, Change, Start, Leave };
    Kind kind = Kind::Leave;
    uint64_t game = 0;    // Join
    std::string address;  // JoinAddress, as typed
    OnlineRace race;      // Host, Change
};

class OnlineScreens {
public:
    struct Outcome {
        std::optional<Screen> next;
        uint32_t message = 0;     // language label for a window
        std::u16string notice{};  // or a window with this text; NOLINT(readability-redundant-member-init)
    };

    static const char* package(Screen screen);
    // Both must live longer.
    void set_data(const std::vector<TrackInfo>* tracks, const LanguageTable* language) {
        tracks_ = tracks;
        language_ = language;
    }
    void set_view(OnlineView view) { view_ = std::move(view); }
    std::vector<OnlineRequest> take_requests() { return std::exchange(requests_, {}); }
    // Where a failed attempt to host or join leads back to.
    Screen before_room() const { return before_room_; }

    void setup(Screen screen, PackagePlayer& page);
    Outcome press(Screen screen, MenuKey key, PackagePlayer& page);
    Outcome type(char c, PackagePlayer& page);
    bool typing() const { return entry_.active(); }
    std::optional<MenuKey> point(Screen screen, const MenuMouse& mouse, PackagePlayer& page);
    void update(Screen screen, double dt_ms, PackagePlayer& page);

private:
    void setup_menu(PackagePlayer& page);
    // Mouse: the arrows of the room, and the button under the pointer becomes the chosen one.
    std::optional<MenuKey> point_arrows(const MenuMouse& mouse, PackagePlayer& page);
    void choose_button(Screen screen, int button, PackagePlayer& page);
    void setup_modes(PackagePlayer& page) const;
    void setup_games(PackagePlayer& page);
    void setup_room(PackagePlayer& page);
    void show_menu(PackagePlayer& page) const;
    void show_games(PackagePlayer& page);
    void show_room(PackagePlayer& page);
    void show_players(PackagePlayer& page) const;
    Outcome press_menu(MenuKey key, PackagePlayer& page);
    Outcome press_modes(MenuKey key, PackagePlayer& page);
    Outcome press_games(MenuKey key);
    Outcome join_chosen();
    Outcome press_room(MenuKey key, PackagePlayer& page);
    void change_race(int row, int step);
    void focus_room_row(int row, PackagePlayer& page);
    void move_room_row(int step, PackagePlayer& page);
    bool room_row_open(int row) const;
    Outcome enter_room(OnlineRequest request, Screen from);
    std::u16string text(uint32_t label) const;

    const std::vector<TrackInfo>* tracks_ = nullptr;
    const LanguageTable* language_ = nullptr;
    OnlineView view_;
    std::vector<OnlineRequest> requests_;
    TextEntry entry_;
    int menu_row_ = 0, mode_row_ = 0, room_row_ = 0;
    uint64_t chosen_game_ = 0;
    size_t first_game_ = 0;  // top of the list
    OnlineRace race_;        // what we host
    Screen before_room_ = Screen::OnlineMenu;
};

}  // namespace nfsu::frontend
