// PLAY ONLINE with whole programs: one creates a game in the menu, the other finds it and joins. Over a lobby server
// that runs in the test, with a race to the end, and over the local network.
#include <chrono>
#include <cstdio>
#include <string>

#include "check.h"
#include "free_port.h"
#include "hidden_game.h"
#include "net/lobby.h"
#include "platform/udp_socket.h"

namespace nfsu::test {
namespace {

namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;

constexpr const char* kOnline = "down,down,down,down,accept,";

std::string times(int count, const std::string& key) {
    std::string out;
    for (int i = 0; i < count; ++i) out += key + ",";
    return out;
}

// The server of lobby_server/ without its command line.
class LocalLobby {
public:
    std::string address() const { return "127.0.0.1:" + std::to_string(socket_.port()); }
    void update() {
        const double now = std::chrono::duration<double>(Clock::now() - start_).count();
        std::vector<net::Datagram> out;
        while (const std::optional<net::Datagram> packet = socket_.receive()) registry_.handle(*packet, now, &out);
        for (const net::Datagram& answer : out) socket_.send(answer.addr, answer.data);
        for (const net::LobbySession& s : registry_.sessions()) (s.info.running ? saw_running : saw_waiting) = true;
    }
    bool empty() const { return registry_.sessions().empty(); }
    bool saw_waiting = false, saw_running = false;

private:
    UdpSocket socket_{{0x7f000001, 0}};
    net::LobbyRegistry registry_{net::LobbyConfig()};
    Clock::time_point start_ = Clock::now();
};

struct Folder {
    explicit Folder(const std::string& name)
        : path(fs::temp_directory_path() / (name + "_" + std::to_string(getpid()))) {}
    Folder(const Folder&) = delete;
    Folder& operator=(const Folder&) = delete;
    Folder(Folder&&) = delete;
    Folder& operator=(Folder&&) = delete;
    ~Folder() {
        std::error_code ignored;
        fs::remove_all(path, ignored);
    }
    fs::path path;
};

std::vector<std::string> arguments(const std::string& game_dir, const std::string& name, const std::string& keys) {
    return {"-data",     game_dir, "-mode",   "menu",  "-background",
            "-mute",     "-res",   "640x480", "-quit", std::to_string(kLongestWait.count()),
            "-net-name", name,     "-keys",   keys,    "-autodrive"};
}

std::vector<std::string> operator+(std::vector<std::string> a, const std::vector<std::string>& b) {
    a.insert(a.end(), b.begin(), b.end());
    return a;
}

}  // namespace

NFSU_TEST_DATA(online_play_lobby_race) {
    const Folder folder("nfsu_online_play");
    LocalLobby lobby;
    const std::string port = std::to_string(free_port());
    // A drag race: Create Game, third mode, the second track (the train of the first one can total a car), down to
    // Start Game. The first tries come too early and say so.
    const std::string create = std::string(kOnline) + "accept,down,down,accept,right,down," + times(60, "accept");
    // The player starts once the host has its game, and only gives the list a moment.
    const std::string join = std::string(kOnline) + "down,accept,wait,accept";
    const auto career = [&](const char* name) { return (folder.path / name).string(); };
    fs::create_directories(folder.path);
    std::string first, second, first_points, second_points;
    {
        const HiddenGame a(folder.path / "host", arguments(game_dir, "Boss", create) +
                                                     std::vector<std::string>{"-lobby", lobby.address(), "-net-port",
                                                                              port, "-career", career("a.txt")});
        const auto serve = [&] { lobby.update(); };
        check(wait_for_logs({&a}, "Net race: host", serve), "the host has opened its game");
        const HiddenGame b(folder.path / "player",
                           arguments(game_dir, "Guest", join) +
                               std::vector<std::string>{"-lobby", lobby.address(), "-career", career("b.txt")});
        wait_for_logs({&a, &b}, "Online reputation: ", serve);
        first = a.logged("Net race: result: ");
        second = b.logged("Net race: result: ");
        first_points = a.logged("Online reputation: ");
        second_points = b.logged("Online reputation: ");
        check(lobby.saw_waiting && lobby.saw_running, "the lobby has seen the waiting room and the running race");
        // Both programs still run: the host withdraws with the result, not only when it quits.
        for (const auto end = Clock::now() + std::chrono::seconds(5); !lobby.empty() && Clock::now() < end;) serve();
        check(lobby.empty(), "the game is gone when the race is over");
    }
    std::printf("     host:   %s; %s\n     player: %s; %s\n", first.c_str(), first_points.c_str(), second.c_str(),
                second_points.c_str());
    check(!first.empty() && first == second, "both programs show the same result");
    check(first.find("Boss finished") != std::string::npos && first.find("Guest finished") != std::string::npos,
          "and both cars have reached the finish");
    const bool host_won = first.rfind("1. Boss", 0) == 0;
    check((host_won ? first_points : second_points).rfind("110, ", 0) == 0, "the winner has 10 points more");
    check((host_won ? second_points : first_points).rfind("100, ", 0) == 0, "the loser stays at the lowest");
}

// The name of the server is looked up in the background: a game created before JOIN GAME was ever open has to
// register once the address is there.
NFSU_TEST_DATA(online_play_lobby_by_name) {
    const Folder folder("nfsu_online_name");
    LocalLobby lobby;
    const std::string address = lobby.address();
    const std::string by_name = "localhost" + address.substr(address.find(':'));
    const HiddenGame a(folder.path / "host",
                       arguments(game_dir, "Boss", std::string(kOnline) + "accept,accept") +
                           std::vector<std::string>{"-lobby", by_name, "-net-port", std::to_string(free_port())});
    const auto serve = [&] { lobby.update(); };
    check(wait_for_logs({&a}, "Net race: host", serve), "the host has opened its game");
    for (const auto end = Clock::now() + std::chrono::seconds(10); lobby.empty() && Clock::now() < end;) serve();
    check(!lobby.empty(), "and the lobby server lists it");
}

NFSU_TEST_DATA(online_play_lan) {
    const Folder folder("nfsu_online_lan");
    const std::string port = std::to_string(free_port());
    // Hidden runs look for games on this computer only, at the port of -net-port.
    const std::vector<std::string> line = {"-lobby", "none", "-net-port", port};
    const HiddenGame a(folder.path / "host",
                       arguments(game_dir, "Boss", std::string(kOnline) + "accept,accept") + line);
    check(wait_for_logs({&a}, "Net race: host"), "the host has opened its game");
    const HiddenGame b(folder.path / "player",
                       arguments(game_dir, "Guest", std::string(kOnline) + "down,accept,wait,accept") + line);
    check(wait_for_logs({&a, &b}, "Net race: 2 player"), "both see each other in the room");
}

}  // namespace nfsu::test
