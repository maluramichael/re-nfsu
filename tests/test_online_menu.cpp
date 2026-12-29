// PLAY ONLINE without a network (engine/frontend/online_screens.h): pages, keys and what the menu asks the app for.
#include <optional>
#include <string>
#include <vector>

#include "assets/chunk.h"
#include "check.h"
#include "core/file.h"
#include "frontend/feng_renderer.h"
#include "frontend/feng_text.h"
#include "frontend/font.h"
#include "frontend/front_end_flow.h"

using namespace nfsu;
using namespace nfsu::frontend;
using nfsu::test::check;

namespace {

using Kind = OnlineRequest::Kind;

void press(FrontEndFlow& flow, MenuKey key, int times = 1) {
    for (int i = 0; i < times; ++i) flow.press(key);
}

std::string shown(const FrontEndFlow& flow, const std::string& name) {
    const int o = find_named(flow.player(), name);
    if (o < 0) return "(missing)";
    const ObjectState& s = flow.player().state(static_cast<size_t>(o));
    for (int p = o; p >= 0; p = flow.player().package().objects[static_cast<size_t>(p)].parent)
        if (!flow.player().state(static_cast<size_t>(p)).visible) return "(hidden)";  // a hidden group hides all in it
    if (s.has_text) return to_utf8(s.text);
    const std::u16string* label = flow.language().find(s.label_hash);
    return label ? to_utf8(*label) : "(none)";
}

FrontEndFlow online_menu(const std::string& game_dir, const std::string& language = "English") {
    FrontEndFlow flow = FrontEndFlow::load(game_dir, language);
    flow.update(3000);
    press(flow, MenuKey::Down, 4);
    press(flow, MenuKey::Accept);
    check(flow.screen() == Screen::OnlineMenu, "PLAY ONLINE is open");
    return flow;
}

void show(FrontEndFlow& flow, OnlineView view) {
    flow.online().set_view(std::move(view));
    flow.update(16);
}

OnlineRequest only_request(FrontEndFlow& flow, Kind kind, const std::string& what) {
    const std::vector<OnlineRequest> requests = flow.online().take_requests();
    check(requests.size() == 1 && requests.front().kind == kind, what);
    return requests.empty() ? OnlineRequest{} : requests.front();
}

std::vector<Font> menu_fonts(const std::string& game_dir, const std::string& language) {
    std::vector<Font> fonts = load_fonts(ChunkFile::load(path_join(game_dir, "Languages/" + language + ".bin")));
    for (const Font& f : load_fonts(ChunkFile::load(path_join(game_dir, "Global/GLOBALA.BUN")))) fonts.push_back(f);
    return fonts;
}

struct Span {
    float left = 0, right = 0;  // on the 640 wide menu screen, 0 is the middle
};

std::optional<Span> text_span(const FrontEndFlow& flow, const PackagePlayer& page, int object,
                              const std::vector<Font>& fonts) {
    const std::optional<TextBox> box = text_box(page, object, &fonts, &flow.language());
    if (!box) return std::nullopt;
    const WorldTransform w = page.world(object);
    return Span{w.origin_x + box->x0 * w.axis_x[0], w.origin_x + box->x1 * w.axis_x[0]};
}

// Every text of the open window stays on the screen.
void check_window_fits(const FrontEndFlow& flow, const std::vector<Font>& fonts, const std::string& what) {
    check(flow.dialog() != nullptr, what + ": a window");
    if (!flow.dialog()) return;
    const PackagePlayer& dialog = *flow.dialog();
    for (size_t i = 0; i < dialog.object_count(); ++i) {
        if (dialog.package().objects[i].type != ObjectType::String || !dialog.state(i).visible) continue;
        if (dialog.world(static_cast<int>(i)).origin_y > 240) continue;  // parked below the screen by the package
        if (const std::optional<Span> span = text_span(flow, dialog, static_cast<int>(i), fonts))
            check(span->left >= -320 && span->right <= 320, what + ": " + dialog.package().objects[i].name + " from " +
                                                                std::to_string(span->left) + " to " +
                                                                std::to_string(span->right));
    }
}

}  // namespace

NFSU_TEST_DATA(online_menu_window_text) {
    for (const std::string language : {"English", "German"}) {
        const std::vector<Font> fonts = menu_fonts(game_dir, language);
        // No connection, full, started, host gone, lost, invalid.
        for (const uint32_t message : {0xca9231e9u, 0x2fb9e887u, 0xbfde26ecu, 0xd23a8f2bu, 0x172d3929u, 0xf89631ddu}) {
            FrontEndFlow flow = online_menu(game_dir, language);
            flow.online_failed(message);
            flow.update(3000);
            check_window_fits(flow, fonts, language + " " + std::to_string(message));
            press(flow, MenuKey::Accept);
            check(!flow.dialog(), "OK closes the window");
        }
    }
}

// The column of the mode ends before that of the connection, in every language of the game.
NFSU_TEST_DATA(online_menu_mode_column) {
    for (const std::string language : {"English", "French", "German", "Italian", "Spanish", "Swedish", "Dutch"}) {
        if (!file_exists(path_join(game_dir, "Languages/" + language + ".bin"))) continue;
        const std::vector<Font> fonts = menu_fonts(game_dir, language);
        FrontEndFlow flow = online_menu(game_dir, language);
        press(flow, MenuKey::Down);
        press(flow, MenuKey::Accept);
        OnlineView view;
        uint64_t key = 0;
        for (const RaceMode mode :
             {RaceMode::Circuit, RaceMode::Sprint, RaceMode::Drag, RaceMode::Drift, RaceMode::LapKnockout})
            view.games.push_back({++key, "Host", mode, 1, 4, false});
        show(flow, view);
        flow.update(3000);
        for (int row = 1; row <= 5; ++row) {
            const std::string number = "_0" + std::to_string(row);
            const auto span = [&](const char* name) {
                return text_span(flow, flow.player(), find_named(flow.player(), name + number), fonts);
            };
            const std::optional<Span> mode = span("Generic_DATA"), connection = span("DISC_DATA");
            check(mode && connection && mode->right < connection->left,
                  language + " " + shown(flow, "Generic_DATA" + number) + " ends before the connection");
        }
    }
}

NFSU_TEST_DATA(online_menu_host) {
    FrontEndFlow flow = online_menu(game_dir);
    press(flow, MenuKey::Accept);
    check(flow.screen() == Screen::OnlineModes && shown(flow, "RoomName_DATA01") == "CIRCUIT", "Create Game: modes");
    press(flow, MenuKey::Accept);
    OnlineRace race = only_request(flow, Kind::Host, "the mode opens a game").race;
    check(flow.screen() == Screen::OnlineRoom && race.mode == RaceMode::Circuit && race.track > 0 && race.laps == 2,
          "a circuit with two laps");

    OnlineView view;
    view.room = OnlineRoom{true, {{"Boss", "GOLF", 700, std::nullopt}}, race};
    show(flow, view);
    check(shown(flow, "PlayerName01") == "Boss" && shown(flow, "RepData01") == "700" &&
              shown(flow, "PlayerCarName01") == "GOLF" && shown(flow, "PlayerName02") == "(hidden)",
          "the host is alone in the room");
    press(flow, MenuKey::Right);
    const OnlineRace other = only_request(flow, Kind::Change, "right on the track changes it").race;
    check(other.track != race.track || other.reverse != race.reverse, "to another one");
    press(flow, MenuKey::Down);
    press(flow, MenuKey::Left);
    check(only_request(flow, Kind::Change, "left on the laps changes them").race.laps == 1, "one lap less");
    press(flow, MenuKey::Down);
    press(flow, MenuKey::Accept);
    check(flow.dialog() && flow.online().take_requests().empty(), "nobody starts alone");
    press(flow, MenuKey::Accept);
    view.room->players.push_back({"Guest", "CIVIC", 100, 80});
    show(flow, view);
    check(shown(flow, "PlayerName02") == "Guest", "a second player");
    press(flow, MenuKey::Accept);
    only_request(flow, Kind::Start, "Start Game starts");
    press(flow, MenuKey::Back);
    only_request(flow, Kind::Leave, "Back closes the game");
    check(flow.screen() == Screen::OnlineModes, "and leads to the modes");
}

NFSU_TEST_DATA(online_menu_join) {
    FrontEndFlow flow = online_menu(game_dir);
    press(flow, MenuKey::Down);
    press(flow, MenuKey::Accept);
    check(flow.screen() == Screen::OnlineGames, "Join Game: list");
    press(flow, MenuKey::Accept);
    check(flow.screen() == Screen::OnlineGames && flow.online().take_requests().empty(), "an empty list has nothing");

    OnlineView view;
    view.lobby_down = true;
    for (uint64_t i = 1; i <= 8; ++i)
        view.games.push_back({i, "Host" + std::to_string(i), RaceMode::Drag, 1, 4, i == 1});
    show(flow, view);
    check(shown(flow, "PlayersName_DATA_01") == "Host1" && shown(flow, "Generic_DATA_01") == "DRAG" &&
              shown(flow, "DISC_DATA_01") == "LAN" && shown(flow, "DISC_DATA_02") == "Internet" &&
              shown(flow, "NumberOfPlayers_DATA_01") == "1/4",
          "name, mode, connection and players");
    check(shown(flow, "Chat_Data_01").find("master server") != std::string::npos, "the lobby server is missing");
    press(flow, MenuKey::Down, 7);
    flow.update(16);
    check(shown(flow, "PlayersName_DATA_06") == "Host8", "the list scrolls");
    view.games.erase(view.games.begin());
    show(flow, view);
    press(flow, MenuKey::Accept);
    check(only_request(flow, Kind::Join, "Accept joins").game == 8, "the chosen game, also when another one is gone");
    check(flow.screen() == Screen::OnlineRoom && flow.online().take_requests().empty(), "waiting in the room");

    view.room = OnlineRoom{false, {{"Boss", "GOLF", 700, std::nullopt}, {"Me", "CIVIC", 100, 80}}, OnlineRace{}};
    show(flow, view);
    check(shown(flow, "JoinGameTitle") == "(hidden)", "a guest cannot start");
    press(flow, MenuKey::Right);
    press(flow, MenuKey::Up);
    check(flow.online().take_requests().empty(), "or change anything");
    flow.online_failed(0xd23a8f2b);
    check(flow.screen() == Screen::OnlineGames && flow.dialog(), "the end of the game leads back to the list");
}

NFSU_TEST_DATA(online_menu_other_version) {
    FrontEndFlow flow = online_menu(game_dir);
    press(flow, MenuKey::Down);
    press(flow, MenuKey::Accept);
    OnlineView view;
    view.version = "dev-1234567";
    view.games = {{1, "Same", RaceMode::Drag, 1, 4, true},
                  {2, "Older", RaceMode::Drag, 1, 4, true, "0.6.0"},
                  {3, "Silent", RaceMode::Drag, 1, 4, false, ""}};
    show(flow, view);
    check(shown(flow, "Rep_Title") == "VERSION" && shown(flow, "Rep_DATA_01") == "dev-1234567" &&
              shown(flow, "Rep_DATA_02") == "0.6.0" && shown(flow, "Rep_DATA_03") == "other version",
          "a column with the version of every game");
    const auto red = [&](const std::string& name) {
        const ObjectState& s = flow.player().state(static_cast<size_t>(find_named(flow.player(), name)));
        const auto* bgr = &s.data.d[data_offset::Color];
        return static_cast<int>(bgr[1]) < 100 && static_cast<int>(bgr[2]) > 200;
    };
    check(!red("PlayersName_DATA_01") && red("PlayersName_DATA_02") && red("NumberOfPlayers_DATA_03"), "in red");
    check(shown(flow, "Chat_Data_05").find("dev-1234567") != std::string::npos, "the own version is on the page");
    press(flow, MenuKey::Down);
    flow.update(16);
    check(red("PlayersName_DATA_02"), "also when the row is chosen");
    press(flow, MenuKey::Accept);
    check(flow.screen() == Screen::OnlineGames && flow.dialog() && flow.online().take_requests().empty(),
          "it cannot be joined");
    const PackagePlayer& dialog = *flow.dialog();
    const int blurb = find_named(dialog, "GenericString_01_DATA");
    check(blurb >= 0, "the window of the original for online messages");
    if (blurb < 0) return;
    const std::string text = to_utf8(dialog.state(static_cast<size_t>(blurb)).text);
    check(text.find("0.6.0") != std::string::npos && text.find("dev-1234567") != std::string::npos,
          "the window names both versions");
}

NFSU_TEST_DATA(online_menu_address) {
    FrontEndFlow flow = online_menu(game_dir);
    press(flow, MenuKey::Up);
    press(flow, MenuKey::Accept);
    check(flow.typing(), "the last row takes an address");
    for (const char c : std::string("192.0.2.16:40 00x/")) flow.type_char(c);
    flow.type_char('\b');
    flow.type_char('\r');
    check(only_request(flow, Kind::JoinAddress, "Enter joins").address == "192.0.2.16:4000", "the address as typed");
    check(flow.screen() == Screen::OnlineRoom && !flow.typing(), "waiting in the room");
    press(flow, MenuKey::Accept);
    only_request(flow, Kind::Leave, "Cancel gives up");
    check(flow.screen() == Screen::OnlineMenu, "back in the menu");

    press(flow, MenuKey::Up);
    press(flow, MenuKey::Accept);
    check(flow.screen() == Screen::CarSelect, "SELECT CAR opens the car selection");
    press(flow, MenuKey::Accept);
    check(flow.screen() == Screen::OnlineMenu, "and comes back");
    press(flow, MenuKey::Back);
    check(flow.screen() == Screen::MainMenu, "Back leaves PLAY ONLINE");
}
