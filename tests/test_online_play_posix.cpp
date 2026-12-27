// PLAY ONLINE with whole programs: one creates a game in the menu, the other finds it and joins. Over a lobby server
// that runs in the test, with a race to the end, and over the local network.
#include <chrono>
#include <cstdio>
#include <string>
#include <thread>

#include "check.h"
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
    }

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
    return {"-data", game_dir, "-mode",     "menu", "-background", "-mute", "-res",      "640x480",
            "-quit", "150",    "-net-name", name,   "-keys",       keys,    "-autodrive"};
}

std::vector<std::string> operator+(std::vector<std::string> a, const std::vector<std::string>& b) {
    a.insert(a.end(), b.begin(), b.end());
    return a;
}

}  // namespace

NFSU_TEST_DATA(online_play_lobby_race) {
    const Folder folder("nfsu_online_play");
    LocalLobby lobby;
    const std::string port = std::to_string(20000 + getpid() % 20000);
    // A drag race: Create Game, third mode, down to Start Game. The first tries come too early and say so.
    const std::string create = std::string(kOnline) + "accept,down,down,accept,down," + times(60, "accept");
    const std::string join = std::string(kOnline) + "down,accept," + times(12, "wait") + "accept";
    const auto career = [&](const char* name) { return (folder.path / name).string(); };
    fs::create_directories(folder.path);
    std::string first, second, first_points, second_points;
    {
        const HiddenGame a(folder.path / "host", arguments(game_dir, "Boss", create) +
                                                     std::vector<std::string>{"-lobby", lobby.address(), "-net-port",
                                                                              port, "-career", career("a.txt")});
        const HiddenGame b(folder.path / "player",
                           arguments(game_dir, "Guest", join) +
                               std::vector<std::string>{"-lobby", lobby.address(), "-career", career("b.txt")});
        const auto end = Clock::now() + std::chrono::seconds(140);
        while ((first_points.empty() || second_points.empty()) && Clock::now() < end) {
            lobby.update();
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            first = a.logged("Net race: result: ");
            second = b.logged("Net race: result: ");
            first_points = a.logged("Online reputation: ");
            second_points = b.logged("Online reputation: ");
        }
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

NFSU_TEST_DATA(online_play_lan) {
    const Folder folder("nfsu_online_lan");
    const std::string port = std::to_string(20001 + getpid() % 20000);
    // Hidden runs look for games on this computer only, at the port of -net-port.
    const std::vector<std::string> line = {"-lobby", "none", "-net-port", port};
    const HiddenGame a(folder.path / "host",
                       arguments(game_dir, "Boss", std::string(kOnline) + "accept,accept") + line);
    const HiddenGame b(
        folder.path / "player",
        arguments(game_dir, "Guest", std::string(kOnline) + "down,accept," + times(8, "wait") + "accept") + line);
    const auto end = Clock::now() + std::chrono::seconds(60);
    const std::string both = "Net race: 2 player";
    while ((a.logged(both).empty() || b.logged(both).empty()) && Clock::now() < end)
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    check(!a.logged(both).empty() && !b.logged(both).empty(), "both see each other in the room");
}

}  // namespace nfsu::test
