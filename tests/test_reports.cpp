// One case or more per kind of report that players have written for any of our games (docs/testing.md, "Reports of
// players"). The names are fixed: a check over all games looks for them.
#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>

#include "../app/options.h"
#include "../app/start_log.h"
#include "check.h"
#include "config/game_folder.h"
#include "core/file.h"
#include "core/frame_clock.h"
#include "core/language.h"
#include "frontend/menu_mouse.h"
#include "gfx/viewport.h"
#include "media/ea_movie.h"
#include "media/movie_names.h"
#include "re/launcher/system.h"
#include "temp_folder.h"

namespace nfsu::test {
namespace {

namespace fs = std::filesystem;

// A folder that passes check_game_folder, without movies, speech or a language other than English.
class GameCopy {
public:
    GameCopy() : folder_("nfsu_test_report_game") {
        for (const char* rel : required_game_files()) {
            const fs::path path = fs::u8path(native_path(path_join(folder_.path(), rel)));
            fs::create_directories(path.parent_path());
            std::ofstream(path) << "x";
        }
    }
    ~GameCopy() {
        std::error_code ignored;
        for (const char* top : {"Global", "FrontEnd", "Languages", "Tracks", "Cars"})
            fs::remove_all(fs::u8path(folder_.file(top)), ignored);
    }
    GameCopy(const GameCopy&) = delete;
    GameCopy& operator=(const GameCopy&) = delete;
    GameCopy(GameCopy&&) = delete;
    GameCopy& operator=(GameCopy&&) = delete;

    const std::string& path() const { return folder_.path(); }

private:
    TempFolder folder_;
};

fs::path repo_root() {
    return fs::path(NFSU_TESTS_DIR).parent_path();
}

std::string file_text(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

// ---- report_no_original_content

// More values than this in one table is the open question of the content check (AGENTS.md, "Hard limits").
constexpr int kTableLimit = 16;

// Larger tables that are there for a reason, each with its size, so a bigger one in the same file still fails.
struct KnownTable {
    const char* file;
    int values;
};
constexpr KnownTable kKnownTables[] = {
    {"engine/validation/png.cpp", 30},     // deflate, RFC 1951: not the original's
    {"engine/media/mad_decoder.cpp", 64},  // intra matrix, ISO 11172-2
    {"engine/media/mpeg1_ac.cpp", 32},     // AC codes, ISO 11172-2
    // Speed.exe 0x6f8100, engine sound family by car. The maintainer has not decided on it yet (NFS-8632).
    {"engine/audio/game_sounds.cpp", 20},
};

int allowed_values(const std::string& file) {
    for (const KnownTable& t : kKnownTables)
        if (file == t.file) return t.values;
    return kTableLimit;
}

bool is_byte_literal(std::string token) {
    token.erase(
        std::remove_if(token.begin(), token.end(), [](char c) { return std::isspace(static_cast<unsigned char>(c)); }),
        token.end());
    while (!token.empty() && (token.back() == 'u' || token.back() == 'U')) token.pop_back();
    if (token.empty()) return false;
    size_t used = 0;
    unsigned long value = 0;
    try {
        value = std::stoul(token, &used, 0);
    } catch (const std::exception&) {
        return false;
    }
    return used == token.size() && value <= 0xff;
}

// The most byte values in one brace list without inner braces, or in one string of \x escapes.
int longest_byte_table(const std::string& source) {
    int longest = 0;
    for (size_t open = source.find('{'); open != std::string::npos; open = source.find('{', open + 1)) {
        const size_t end = source.find_first_of("{}", open + 1);
        if (end == std::string::npos || source[end] != '}') continue;
        int values = 0;
        size_t start = open + 1;
        while (start < end) {
            const size_t comma = (std::min)(source.find(',', start), end);
            const std::string token = source.substr(start, comma - start);
            if (is_byte_literal(token))
                ++values;
            else if (token.find_first_not_of(" \t\r\n") != std::string::npos) {
                values = 0;
                break;
            }
            start = comma + 1;
        }
        longest = (std::max)(longest, values);
    }
    int escapes = 0;
    for (size_t i = 0; i < source.size(); ++i) {
        if (source.compare(i, 2, "\\x") == 0)
            longest = (std::max)(longest, ++escapes);
        else if (source[i] == '"' || source[i] == '\n')
            escapes = 0;
    }
    return longest;
}

bool is_picture(const fs::path& path) {
    const std::string ext = lower(path.extension().string());
    for (const char* picture :
         {".png", ".jpg", ".jpeg", ".bmp", ".gif", ".ico", ".icns", ".tga", ".dds", ".webp", ".svg", ".tif"})
        if (ext == picture) return true;
    return false;
}

// Pictures of the repo, as paths with "/", without docs/images and the folders that are not checked in.
std::vector<std::string> pictures_outside_docs_images(const fs::path& root) {
    std::vector<std::string> out;
    for (fs::recursive_directory_iterator it(root), end; it != end; ++it) {
        const std::string name = it->path().filename().string();
        if (fs::is_directory(it->path())) {
            if (name[0] == '.' || name.rfind("build", 0) == 0) it.disable_recursion_pending();
            continue;
        }
        const std::string rel = fs::relative(it->path(), root).generic_string();
        if (is_picture(it->path()) && rel.rfind("docs/images/", 0) != 0) out.push_back(rel);
    }
    return out;
}

}  // namespace

NFSU_TEST(report_portable) {
    check(app::parse_options({"-data", "E:\\Games\\NFSU"}).data_dir == "E:\\Games\\NFSU",
          "the game program takes -data without the launcher");
    check(app::parse_options({}).data_dir == program_directory(), "without -data: the folder the program lies in");
    const GameCopy copy;
    check(pick_game_folder({"", copy.path()}) == copy.path(), "a program inside the original's folder finds it");
    for (const char* name : {"nfsu.ini", "nfsu.log", "nfsu-career.txt", "nfsu-profiles"})
        check(program_file(name) == path_join(program_directory(), name), std::string(name) + " beside the program");
}

NFSU_TEST(report_other_edition) {
    const GameCopy copy;
    check(check_game_folder(copy.path()).ok, "no movie, no speech, only English texts: the game starts");
    const std::string line = app::game_data_line(copy.path());
    check(line.find("speech none") != std::string::npos && line.find("0 movies") != std::string::npos &&
              line.find("German") != std::string::npos,
          "the log names what the copy lacks: " + line);
    check(std::string(pick_language(copy.path(), "German", "").name) == "English",
          "a language without its file does not stop the start");
    remove_file(path_join(copy.path(), required_game_files().back()));
    const GameFolderCheck broken = check_game_folder(copy.path());
    check(!broken.ok && broken.missing == required_game_files().back(), "a needed file is missing");
    const std::string message = game_folder_problem(broken.missing);
    check(message.find(broken.missing) != std::string::npos && message.find("Choose the folder") != std::string::npos,
          "one message with the file name and what to do: " + message);
}

// The program and the game in folders that no code page can spell. Without the game files it ends by itself.
NFSU_TEST(report_folder_names_program) {
    const TempFolder folder("nfsu_test_report_names");
    const std::string programs = folder.file(kForeignName);
    fs::create_directory(system_path(programs));
    const std::string exe = path_join(programs, fs::path(NFSU_APP_EXE).filename().u8string());
    fs::copy_file(NFSU_APP_EXE, system_path(exe));
    re::launcher::Run start;
    start.exe = exe;
    start.args = {"-data", path_join(programs, "game"), "-mode", "menu", "-background", "-mute", "-quit", "1"};
    start.wait = true;
    start.timeout_ms = 60000;
    check(re::launcher::run(start).started, "the program starts");
    const std::string log = file_text(system_path(path_join(programs, "nfsu.log")));
    check(log.find("Game data: " + path_join(programs, "game")) != std::string::npos,
          "the log lies beside the program and names the folder of the game: " + log);
    std::error_code ignored;
    fs::remove_all(system_path(programs), ignored);
}

NFSU_TEST(report_start_failure_log) {
    const std::string program = app::program_line("1.2.3");
    check(program.rfind("nfsu 1.2.3 on ", 0) == 0 && program.size() > std::string("nfsu 1.2.3 on ").size(),
          "version and system: " + program);
    const GameCopy copy;
    check(app::game_data_line(copy.path()).rfind("Game data: " + copy.path(), 0) == 0, "edition of the game data");
    const std::string missing = app::game_data_line(path_join(copy.path(), "nowhere"));
    check(missing.find(required_game_files().front()) != std::string::npos, "not the game: " + missing);
}

NFSU_TEST(report_wide_screen) {
    for (const int width : {3440, 5120}) {
        constexpr int kHeight = 1440;
        const ScreenRect view = full_screen(width, kHeight);
        check(view.x == 0 && view.w == float(width) && view.h == float(kHeight), "the 3D view fills the screen");
        for (const bool integer : {false, true}) {
            const ScreenRect ui = ui_rect(width, kHeight, integer);
            check(ui.h == float(kHeight) && ui.w == 1920 && ui.x == float(width - 1920) / 2 && ui.y == 0,
                  "interface: full height, 4:3, in the middle");
            MouseState mouse;
            mouse.inside = true;
            mouse.x = int(ui.x);
            mouse.y = 0;
            const frontend::MenuPointer top_left = frontend::menu_pointer(mouse, ui);
            mouse.x = int(ui.x + ui.w) - 1;
            mouse.y = kHeight - 1;
            const frontend::MenuPointer bottom_right = frontend::menu_pointer(mouse, ui);
            check(top_left.inside && top_left.x < -319 && top_left.y < -239, "the mouse reaches the top left");
            check(bottom_right.inside && bottom_right.x > 319 && bottom_right.y > 239, "and the bottom right");
            mouse.x = width - 1;
            check(!frontend::menu_pointer(mouse, ui).inside, "beside the interface is beside it");
        }
    }
}

NFSU_TEST(report_long_uptime) {
    constexpr double kFrame = 1.0 / 60;
    constexpr double kFourWeeks = 28 * 24 * 3600.0;
    constexpr double kWrapOfMs = 4294967.296;  // 32 bit milliseconds wrap after 49.7 days
    for (const double start : {kFourWeeks, kWrapOfMs - 0.5}) {
        FrameClock clock(start, 1);
        bool exact = true;
        for (int i = 1; i <= 120; ++i) exact = exact && std::fabs(clock.step(start + i * kFrame) - kFrame) < 1e-6;
        check(exact, "every step is a sixtieth of a second at " + std::to_string(start) + " s");
    }
}

NFSU_TEST(report_movies) {
    const TempFolder movies("nfsu_test_report_movies");
    const GameLanguage& german = *find_language("German");
    check(media::find_movie(movies.path(), "THX_logo", german).empty(), "a movie the copy does not have is left out");
    movies.write("THX_logo.mad", "not a movie");
    const std::string found = media::find_movie(movies.path(), "THX_logo", german);
    check(found == movies.file("THX_logo.mad"), "the file that is there is taken");
    for (const std::string& bytes : {std::string(), std::string("not a movie")}) {
        bool threw = false;
        try {
            const media::EaMovie movie(std::vector<uint8_t>(bytes.begin(), bytes.end()));
        } catch (const std::exception&) {
            threw = true;  // MovieMode logs it and opens the next one
        }
        check(threw, "a movie that cannot be read throws and is skipped");
    }
}

NFSU_TEST(report_no_original_content) {
    const fs::path root = repo_root();
    int sources = 0;
    std::string assembly, tables, pictures;  // the offenders, so one line names all of them
    for (const char* folder : {"engine", "app", "launcher", "setup"}) {
        for (const fs::directory_entry& entry : fs::recursive_directory_iterator(root / folder)) {
            const std::string ext = entry.path().extension().string();
            if (ext != ".cpp" && ext != ".h") continue;
            const std::string source = file_text(entry.path());
            const std::string rel = fs::relative(entry.path(), root).generic_string();
            if (source.find("__asm") != std::string::npos) assembly += " " + rel;
            if (longest_byte_table(source) > allowed_values(rel)) tables += " " + rel;
            ++sources;
        }
    }
    check(sources > 100, "the sources were read");
    check(assembly.empty(), "no inline machine code:" + assembly);
    check(tables.empty(), "no byte table above the limit:" + tables);
    const std::string notice = file_text(root / "NOTICE");
    for (const std::string& picture : pictures_outside_docs_images(root))
        if (notice.find(picture) == std::string::npos) pictures += " " + picture;
    check(pictures.empty(), "every picture outside docs/images is listed in NOTICE:" + pictures);
}

NFSU_TEST(report_readme) {
    const std::string readme = lower(file_text(repo_root() / "README.md"));
    const auto says = [&](const char* text) { return readme.find(text) != std::string::npos; };
    check(says("64-bit windows 10 and 11"), "64 bit Windows 10 and 11 work");
    check(says("re-nfsu-linux-x86_64.tar.gz") && says("docs/macos.md"), "what runs on Linux and macOS, how to get it");
    check(says("german pc copy"), "which editions work");
    check(says("nfsu.log"), "where the log is");
    check(says("/issues/new"), "how to report a problem");
}

}  // namespace nfsu::test
