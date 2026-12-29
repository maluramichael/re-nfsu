#include "frontend/online_screens.h"

#include <algorithm>
#include <array>

#include "core/hash.h"
#include "frontend/feng_hash.h"
#include "frontend/feng_text.h"
#include "frontend/options_screens.h"

namespace nfsu::frontend {
namespace {

constexpr uint32_t kCreateGame = 0xd0d7c610;
constexpr uint32_t kJoinGame = 0xcb006f6c;
constexpr uint32_t kStartGame = 0x4fc29dca;
constexpr uint32_t kReputation = 0x48fe0f32;
constexpr uint32_t kConnecting = 0xa8f7bf1b;                  // "Waiting for players..."
constexpr uint32_t kNotEnoughPlayers = 0x3fde4e67;            // "There are not enough joined users to start this game."
constexpr const char16_t* kJoinAddress = u"JOIN IP ADDRESS";  // the original has no such entry, nor a text for it
constexpr size_t kAddressLength = 21;                         // 255.255.255.255:65535

// The six buttons of MU_OnlineMenu.fng from the top. The original goes from here to its server: ranked and unranked
// games, news, rankings. Four of them do what is left without it.
constexpr std::array<const char*, 4> kMenuRows = {"RankedGame", "UnrankGame", "SelectCar", "NEWS"};
enum MenuRow { kHostRow, kJoinRow, kCarRow, kAddressRow };

struct ModeRow {
    RaceMode mode;
    uint32_t label;
};
constexpr std::array<ModeRow, 5> kModeRows = {{{RaceMode::Circuit, 0xd14b7fcd},
                                               {RaceMode::Sprint, 0x817e429a},
                                               {RaceMode::Drag, 0x8d9a96d8},
                                               {RaceMode::Drift, 0x40ed9413},
                                               {RaceMode::LapKnockout, 0x7019fb10}}};
constexpr std::array<int, 3> kRed = {255, 48, 48};  // our own
// The texts of a row in the list of games.
constexpr std::array<const char*, 5> kRowTexts = {"PlayersName_DATA", "Generic_DATA", "DISC_DATA",
                                                  "NumberOfPlayers_DATA", "Rep_DATA"};
constexpr int kModeSlots = 10, kGameSlots = 6, kPlayerSlots = 4, kPingIcons = 6;
// The mode stands in a column of the original that we fill ourselves: up to here before CONNECTION begins (font units).
constexpr float kModeWidth = 130;

// MU_Online4PlayerGameDialogueBox.fng: two settings and two buttons.
constexpr std::array<const char*, 4> kRoomRows = {"TrackNameTitle", "LapsTitle", "JoinGameTitle", "CancelGameTitle"};
enum RoomRow { kTrackRow, kLapsRow, kStartRow, kLeaveRow };

std::string numbered(const std::string& name, int number) {
    return name + (number < 10 ? "0" : "") + std::to_string(number);
}

uint32_t mode_label(RaceMode mode) {
    for (const ModeRow& row : kModeRows)
        if (row.mode == mode) return row.label;
    return kModeRows.front().label;
}

// Only these ask for a number of laps: a knockout has one less than players.
bool has_laps(RaceMode mode) {
    return mode == RaceMode::Circuit || mode == RaceMode::Drift;
}

// Everything directly in the group, but not the group itself: that would hide what is shown again later.
void hide_members(PackagePlayer& page, const std::string& group) {
    const int parent = find_named(page, group);
    const std::vector<FengObject>& objects = page.package().objects;
    for (size_t i = 0; i < objects.size(); ++i)
        if (parent >= 0 && objects[i].parent == parent) page.set_visible(static_cast<int>(i), false);
}

void disable_buttons(PackagePlayer& page) {
    for (size_t i = 0; i < page.object_count(); ++i) page.set_enabled(static_cast<int>(i), false);
}

void run_named(PackagePlayer& page, const std::string& object, const char* script) {
    const int o = find_named(page, object);
    if (o >= 0) page.run_script(o, feng_hash(script));
}

// The bar and the texts of a row have the scripts, but nothing in the package starts them.
void light_row(PackagePlayer& page, int focus) {
    for (int slot = 1; slot <= kGameSlots; ++slot) {
        const std::string number = "_" + numbered("", slot);
        const bool lit = focus >= 0 && find_named(page, "HighLight" + number) == focus;
        run_named(page, "HighLight" + number, lit ? "HighLight" : "UnHighLight");
        for (const char* part : kRowTexts) run_named(page, part + number, lit ? "HighLight" : "UnHighLight");
    }
}

// Bars of the connection, the limits are our own.
std::string version_text(const std::string& version) {
    return version.empty() ? "other version" : version;
}

// The rows of games of another version in red.
void color_rows(PackagePlayer& page, const std::vector<OnlineGame>& games, size_t first) {
    for (size_t slot = 0; slot < kGameSlots && first + slot < games.size(); ++slot) {
        if (!games[first + slot].other_version) continue;
        const std::string number = "_" + numbered("", static_cast<int>(slot) + 1);
        for (const char* name : kRowTexts) page.set_color(find_named(page, name + number), kRed[0], kRed[1], kRed[2]);
    }
}

int ping_bars(int latency_ms) {
    constexpr std::array<int, 5> kLimits = {60, 100, 150, 250, 400};
    return kPingIcons - static_cast<int>(std::count_if(kLimits.begin(), kLimits.end(),
                                                       [&](int limit) { return latency_ms > limit; }));
}

}  // namespace

const char* OnlineScreens::package(Screen screen) {
    switch (screen) {
        case Screen::OnlineModes:
            return "MU_OnlineGameModeSelect.fng";
        case Screen::OnlineGames:
            return "MU_OnlineGameRoom.fng";
        case Screen::OnlineRoom:
            return "MU_Online4PlayerGameDialogueBox.fng";
        default:
            return "MU_OnlineMenu.fng";
    }
}

std::u16string OnlineScreens::text(uint32_t label) const {
    return language_text(*language_, label, u"");
}

void OnlineScreens::setup(Screen screen, PackagePlayer& page) {
    entry_.stop();
    if (screen == Screen::OnlineMenu) setup_menu(page);
    if (screen == Screen::OnlineModes) setup_modes(page);
    if (screen == Screen::OnlineGames) setup_games(page);
    if (screen == Screen::OnlineRoom) setup_room(page);
}

void OnlineScreens::update(Screen screen, double dt_ms, PackagePlayer& page) {
    entry_.update(static_cast<float>(dt_ms));
    if (screen == Screen::OnlineMenu) show_menu(page);
    if (screen == Screen::OnlineGames) show_games(page);
    if (screen == Screen::OnlineRoom) show_room(page);
}

OnlineScreens::Outcome OnlineScreens::press(Screen screen, MenuKey key, PackagePlayer& page) {
    switch (screen) {
        case Screen::OnlineMenu:
            return press_menu(key, page);
        case Screen::OnlineModes:
            return press_modes(key, page);
        case Screen::OnlineGames:
            return press_games(key);
        case Screen::OnlineRoom:
            return press_room(key, page);
        default:
            return {};
    }
}

OnlineScreens::Outcome OnlineScreens::enter_room(OnlineRequest request, Screen from) {
    requests_.push_back(std::move(request));
    before_room_ = from;
    room_row_ = kTrackRow;
    view_.room.reset();
    return {Screen::OnlineRoom};
}

// ---- main page

void OnlineScreens::setup_menu(PackagePlayer& page) {
    page.set_label(find_named(page, kMenuRows[kHostRow]), kCreateGame);
    page.set_label(find_named(page, kMenuRows[kJoinRow]), kJoinGame);
    for (const char* name : {"RANKING", "Online_Options"}) {
        hide_named(page, name);
        page.set_enabled(find_named(page, name), false);
    }
    run_named(page, "Description", "FadeIn");
    page.set_focus(find_named(page, kMenuRows[static_cast<size_t>(menu_row_)]));
    show_menu(page);
}

void OnlineScreens::show_menu(PackagePlayer& page) const {
    set_named_text(page, kMenuRows[kAddressRow], entry_.active() ? widen(entry_.shown()) : kJoinAddress);
    set_named_text(page, "Description", text(kReputation) + widen(": " + std::to_string(view_.reputation)));
}

OnlineScreens::Outcome OnlineScreens::press_menu(MenuKey key, PackagePlayer& page) {
    if (entry_.active()) {
        if (key == MenuKey::Left || key == MenuKey::Right) entry_.move(key == MenuKey::Left ? -1 : 1);
        if (key == MenuKey::Accept) return type('\r', page);
        return {};
    }
    if (key == MenuKey::Back) return {Screen::MainMenu};
    if (key == MenuKey::Up || key == MenuKey::Down) {
        const int count = static_cast<int>(kMenuRows.size());
        menu_row_ = (menu_row_ + (key == MenuKey::Up ? count - 1 : 1)) % count;
        page.set_focus(find_named(page, kMenuRows[static_cast<size_t>(menu_row_)]));
    }
    if (key != MenuKey::Accept) return {};
    switch (menu_row_) {
        case kHostRow:
            return {Screen::OnlineModes};
        case kJoinRow:
            return {Screen::OnlineGames};
        case kCarRow:
            return {Screen::CarSelect};
        default:
            entry_.start(kAddressLength, ".:");
            return {};
    }
}

OnlineScreens::Outcome OnlineScreens::type(char c, PackagePlayer& page) {
    const TextEntry::Event event = entry_.put(c);
    show_menu(page);
    if (event != TextEntry::Event::Accepted) return {};
    OnlineRequest request;
    request.kind = OnlineRequest::Kind::JoinAddress;
    request.address = entry_.text();
    return enter_room(std::move(request), Screen::OnlineMenu);
}

// ---- race to host

void OnlineScreens::setup_modes(PackagePlayer& page) const {
    hide_named(page, "RoomName_Title");
    hide_named(page, "PlayerName_Title");
    for (const char* name :
         {"INFO GROUP", "GameMode_DATA", "mouse_over_L", "mouse_over_R", "mouse_over_U", "mouse_over_D"})
        hide_named(page, name);
    for (int slot = 1; slot <= kModeSlots; ++slot) {
        const int row = find_named(page, numbered("RoomName_DATA", slot));
        const bool used = slot <= static_cast<int>(kModeRows.size());
        page.set_visible(row, used);
        page.set_enabled(row, used);
        if (used) page.set_label(row, kModeRows[static_cast<size_t>(slot - 1)].label);
    }
    page.set_focus(find_named(page, numbered("RoomName_DATA", mode_row_ + 1)));
}

OnlineScreens::Outcome OnlineScreens::press_modes(MenuKey key, PackagePlayer& page) {
    if (key == MenuKey::Back) return {Screen::OnlineMenu};
    if (key == MenuKey::Up || key == MenuKey::Down) {
        const int count = static_cast<int>(kModeRows.size());
        mode_row_ = (mode_row_ + (key == MenuKey::Up ? count - 1 : 1)) % count;
        page.set_focus(find_named(page, numbered("RoomName_DATA", mode_row_ + 1)));
    }
    if (key != MenuKey::Accept) return {};
    race_ = OnlineRace{};
    race_.mode = kModeRows[static_cast<size_t>(mode_row_)].mode;
    if (!has_laps(race_.mode)) race_.laps = 1;
    const std::vector<TrackEntry> tracks = quick_race_tracks(*tracks_, race_.mode);
    if (tracks.empty()) return {};
    race_.track = tracks.front().id;
    race_.reverse = tracks.front().reverse;
    OnlineRequest request;
    request.kind = OnlineRequest::Kind::Host;
    request.race = race_;
    const Outcome outcome = enter_room(std::move(request), Screen::OnlineModes);
    view_.room = OnlineRoom{true, {}, race_};  // shown until the app says who is there
    return outcome;
}

// ---- list of games

void OnlineScreens::setup_games(PackagePlayer& page) {
    disable_buttons(page);  // most texts of a row are buttons of their own
    hide_members(page, "STATS GROUP");
    for (const char* name :
         {"CHAT TITLE GROUP", "CarName_Title", "Disc_Title", "RaceMode_Area_Title_2", "CreateGame", "ButtonIcon",
          "mouse_over_L", "mouse_over_R", "mouse_over_L_02", "mouse_over_R_02", "mouse_over_U_02", "mouse_over_D_02"})
        hide_named(page, name);
    page.set_label(find_named(page, "RaceMode_Area_Title"), kJoinGame);
    set_named_text(page, "Rep_Title", std::u16string(u"VERSION"));  // the column of the reputation, which we lack
    set_named_text(page, "NumberOfPlayers_Title", std::u16string());
    set_named_text(page, "Generic_Title", std::u16string(u"MODE"));  // no such word in the texts of the original
    first_game_ = 0;
    show_games(page);
}

void OnlineScreens::show_games(PackagePlayer& page) {
    const std::vector<OnlineGame>& games = view_.games;
    size_t chosen = 0;
    for (size_t i = 0; i < games.size(); ++i)
        if (games[i].key == chosen_game_) chosen = i;
    chosen_game_ = games.empty() ? 0 : games[chosen].key;
    constexpr auto kSlots = static_cast<size_t>(kGameSlots);
    if (chosen < first_game_) first_game_ = chosen;
    if (chosen >= first_game_ + kSlots) first_game_ = chosen - kSlots + 1;
    for (size_t slot = 0; slot < kSlots; ++slot) {
        const size_t i = first_game_ + slot;
        const std::string number = "_" + numbered("", static_cast<int>(slot) + 1);
        const bool used = i < games.size();
        page.set_enabled(find_named(page, "HighLight" + number), used);
        for (const char* name : kRowTexts) show_named(page, name + number, used);
        if (!used) continue;
        const OnlineGame& game = games[i];
        set_named_text(page, "Rep_DATA" + number, version_text(game.other_version.value_or(view_.version)));
        set_named_text(page, "PlayersName_DATA" + number, game.name);
        const int mode = find_named(page, "Generic_DATA" + number);
        page.set_label(mode, mode_label(game.mode));
        page.fit_text(mode, kModeWidth);
        set_named_text(page, "DISC_DATA" + number, std::string(game.lan ? "LAN" : "Internet"));
        set_named_text(page, "NumberOfPlayers_DATA" + number,
                       std::to_string(game.players) + "/" + std::to_string(game.max_players));
    }
    const int focus =
        games.empty() ? -1 : find_named(page, numbered("HighLight_", static_cast<int>(chosen - first_game_) + 1));
    if (page.focus() != focus) {
        page.set_focus(focus);
        light_row(page, focus);
    }
    color_rows(page, games, first_game_);  // after light_row, whose scripts set the colours too
    set_named_text(page, "Chat_Data_01", view_.lobby_down ? text(kServerDownText) : std::u16string());
    set_named_text(page, "Chat_Data_05", "Your version: " + view_.version);
}

OnlineScreens::Outcome OnlineScreens::press_games(MenuKey key) {
    if (key == MenuKey::Back) return {Screen::OnlineMenu};
    const auto chosen = std::find_if(view_.games.begin(), view_.games.end(),
                                     [&](const OnlineGame& game) { return game.key == chosen_game_; });
    if (chosen == view_.games.end()) return {};
    if (key == MenuKey::Up && chosen != view_.games.begin()) chosen_game_ = std::prev(chosen)->key;
    if (key == MenuKey::Down && std::next(chosen) != view_.games.end()) chosen_game_ = std::next(chosen)->key;
    if (key != MenuKey::Accept) return {};
    return join_chosen();
}

OnlineScreens::Outcome OnlineScreens::join_chosen() {
    const auto chosen = std::find_if(view_.games.begin(), view_.games.end(),
                                     [&](const OnlineGame& game) { return game.key == chosen_game_; });
    if (chosen == view_.games.end()) return {};
    if (chosen->other_version) {
        Outcome outcome;
        outcome.notice =
            widen("Different versions cannot play together.\nHost: " + version_text(*chosen->other_version) +
                  "\nYou: " + view_.version);
        return outcome;
    }
    OnlineRequest request;
    request.kind = OnlineRequest::Kind::Join;
    request.game = chosen_game_;
    return enter_room(std::move(request), Screen::OnlineGames);
}

// ---- room

void OnlineScreens::setup_room(PackagePlayer& page) {
    disable_buttons(page);
    for (const char* row : kRoomRows) run_named(page, row, "APPEAR");
    page.set_label(find_named(page, "JoinGameTitle"), kStartGame);
    show_room(page);
    focus_room_row(room_row_open(room_row_) ? room_row_ : kLeaveRow, page);
}

bool OnlineScreens::room_row_open(int row) const {
    if (row == kLeaveRow) return true;
    if (!view_.room || !view_.room->host) return false;
    return row != kLapsRow || has_laps(race_.mode);
}

void OnlineScreens::show_room(PackagePlayer& page) {
    const bool host = view_.room && view_.room->host;
    const OnlineRace* race = view_.room && view_.room->race ? &*view_.room->race : nullptr;
    const uint32_t title = race ? mode_label(race->mode) : kConnecting;
    set_named_text(page, "Player_Title", text(title) + widen("  -  " + view_.version));
    show_players(page);
    set_named_text(page, "TrackNameData",
                   race ? language_label(*language_, track_name_label(race->track, race->reverse)) : std::u16string());
    const bool laps = race && has_laps(race->mode);
    for (const char* name : {"LapsTitle", "LapsData"}) show_named(page, name, laps);
    set_named_text(page, "LapsData", laps ? std::to_string(race->laps) : std::string());
    for (const char* name : {"mouse_over_L_01", "mouse_over_R_01"}) show_named(page, name, host);
    for (const char* name : {"mouse_over_L_02", "mouse_over_R_02"}) show_named(page, name, host && laps);
    show_named(page, "JoinGameTitle", host);
    for (int row = kTrackRow; row <= kLeaveRow; ++row)
        page.set_enabled(find_named(page, kRoomRows[static_cast<size_t>(row)]), room_row_open(row));
}

void OnlineScreens::show_players(PackagePlayer& page) const {
    const std::vector<OnlinePlayer> none;
    const std::vector<OnlinePlayer>& players = view_.room ? view_.room->players : none;
    for (int slot = 1; slot <= kPlayerSlots; ++slot) {
        const bool used = slot <= static_cast<int>(players.size());
        for (const char* name :
             {"PlayerName", "RepTitle", "RepData", "CarTitle", "PlayerCarName", "PingTitle", "Ping_Group_"})
            show_named(page, numbered(name, slot), used);
        const std::optional<int> latency = used ? players[static_cast<size_t>(slot - 1)].latency_ms : std::nullopt;
        const int bars = latency ? ping_bars(*latency) : 0;
        show_named(page, numbered("PingTitle", slot), latency.has_value());
        for (int icon = 1; icon <= kPingIcons; ++icon)
            show_named(page, numbered("Ping_" + std::to_string(slot) + "_", icon), icon <= bars);
        if (!used) continue;
        const OnlinePlayer& player = players[static_cast<size_t>(slot - 1)];
        set_named_text(page, numbered("PlayerName", slot), player.name);
        set_named_text(page, numbered("RepData", slot), std::to_string(player.reputation));
        set_named_text(page, numbered("PlayerCarName", slot), player.car);
    }
}

void OnlineScreens::focus_room_row(int row, PackagePlayer& page) {
    room_row_ = row;
    page.set_focus(find_named(page, kRoomRows[static_cast<size_t>(row)]));
    run_named(page, "HighLight01", row == kTrackRow ? "POS 01" : row == kLapsRow ? "POS 02" : "HIDE");
    run_named(page, "Highlight_1", row == kStartRow ? "POS 01" : row == kLeaveRow ? "POS 02" : "HIDE");
}

void OnlineScreens::move_room_row(int step, PackagePlayer& page) {
    const int count = static_cast<int>(kRoomRows.size());
    int row = room_row_;
    do row = (row + step + count) % count;
    while (!room_row_open(row));
    focus_room_row(row, page);
}

void OnlineScreens::change_race(int row, int step) {
    if (row == kLapsRow) {
        QuickRaceOptions options;
        options.laps = race_.laps;
        step_quick_race_row(options, QuickRaceRow::Laps, step);
        race_.laps = options.laps;
    } else {
        const std::vector<TrackEntry> tracks = quick_race_tracks(*tracks_, race_.mode);
        const auto now = std::find_if(tracks.begin(), tracks.end(), [&](const TrackEntry& t) {
            return t.id == race_.track && t.reverse == race_.reverse;
        });
        const size_t count = tracks.size();
        const size_t next = (static_cast<size_t>(now - tracks.begin()) + (step < 0 ? count - 1 : 1)) % count;
        race_.track = tracks[next].id;
        race_.reverse = tracks[next].reverse;
    }
    OnlineRequest request;
    request.kind = OnlineRequest::Kind::Change;
    request.race = race_;
    requests_.push_back(std::move(request));
}

OnlineScreens::Outcome OnlineScreens::press_room(MenuKey key, PackagePlayer& page) {
    const bool leave = key == MenuKey::Back || (key == MenuKey::Accept && room_row_ == kLeaveRow);
    if (leave) {
        requests_.emplace_back();  // Leave
        return {before_room_};
    }
    const int step = key == MenuKey::Left || key == MenuKey::Up ? -1 : 1;
    switch (key) {
        case MenuKey::Up:
        case MenuKey::Down:
            move_room_row(step, page);
            return {};
        case MenuKey::Left:
        case MenuKey::Right:
            if (room_row_ == kTrackRow || room_row_ == kLapsRow)
                change_race(room_row_, step);
            else
                move_room_row(step, page);
            return {};
        case MenuKey::Accept:
            break;
        default:
            return {};
    }
    if (room_row_ != kStartRow) return {};
    if (!view_.room || view_.room->players.size() < 2) return {std::nullopt, kNotEnoughPlayers};
    OnlineRequest request;
    request.kind = OnlineRequest::Kind::Start;
    requests_.push_back(std::move(request));
    return {};
}

// ---- mouse

std::optional<MenuKey> OnlineScreens::point_arrows(const MenuMouse& mouse, PackagePlayer& page) {
    for (const int row : {kTrackRow, kLapsRow}) {
        if (!room_row_open(row)) continue;
        const bool left = mouse.over(page, numbered("mouse_over_L_", row + 1));
        if (!left && !mouse.over(page, numbered("mouse_over_R_", row + 1))) continue;
        focus_room_row(row, page);
        return left ? MenuKey::Left : MenuKey::Right;
    }
    return std::nullopt;
}

void OnlineScreens::choose_button(Screen screen, int button, PackagePlayer& page) {
    // Number of the button in a list of names, or nothing.
    const auto number = [&](int count, const auto& name) -> std::optional<int> {
        for (int i = 0; i < count; ++i)
            if (find_named(page, name(i)) == button) return i;
        return std::nullopt;
    };
    if (screen == Screen::OnlineMenu) {
        const auto name = [](int i) { return std::string(kMenuRows[static_cast<size_t>(i)]); };
        menu_row_ = number(static_cast<int>(kMenuRows.size()), name).value_or(menu_row_);
        page.set_focus(button);
    } else if (screen == Screen::OnlineModes) {
        const auto name = [](int i) { return numbered("RoomName_DATA", i + 1); };
        mode_row_ = number(static_cast<int>(kModeRows.size()), name).value_or(mode_row_);
        page.set_focus(button);
    } else if (screen == Screen::OnlineGames) {
        const std::optional<int> slot = number(kGameSlots, [](int i) { return numbered("HighLight_", i + 1); });
        const size_t game = first_game_ + static_cast<size_t>(slot.value_or(0));
        if (slot && game < view_.games.size()) chosen_game_ = view_.games[game].key;
    } else {
        const auto name = [](int i) { return std::string(kRoomRows[static_cast<size_t>(i)]); };
        const std::optional<int> row = number(static_cast<int>(kRoomRows.size()), name);
        if (row && *row != room_row_) focus_room_row(*row, page);
    }
}

std::optional<MenuKey> OnlineScreens::point(Screen screen, const MenuMouse& mouse, PackagePlayer& page) {
    if (screen == Screen::OnlineRoom && mouse.clicked())
        if (const std::optional<MenuKey> arrow = point_arrows(mouse, page)) return arrow;
    const int button = mouse.button(page);
    if (button < 0) return std::nullopt;
    choose_button(screen, button, page);
    return mouse.clicked() ? std::optional(MenuKey::Accept) : std::nullopt;
}

}  // namespace nfsu::frontend
