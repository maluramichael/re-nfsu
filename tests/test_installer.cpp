// The built setup, run silently: `/S /game` and `/S /uninstall` with `/testroot` (docs/installer.md). Everything goes
// below a temp folder and HKCU\Software\re-nfsu-test; Start menu, desktop, Apps and a real installation are not
// touched. The game folder is made of stubs, the setup only looks whether the required files are there.
#include <string>
#include <vector>

#include "check.h"
#include "config/game_folder.h"
#include "core/file.h"
#include "core/wide_text_win32.h"
#include "platform/os.h"
#include "temp_folder.h"

namespace nfsu::test {
namespace {

constexpr DWORD kRunMs = 60000;

// Exit code of the command line; -1 if it did not start or did not end in time (then it is ended).
int run(const std::string& command) {
    std::wstring line = wide_from_utf8(command);
    STARTUPINFOW si = {sizeof(si)};
    PROCESS_INFORMATION pi = {};
    if (!CreateProcessW(nullptr, line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi))
        return -1;
    DWORD code = DWORD(-1);
    if (WaitForSingleObject(pi.hProcess, kRunMs) != WAIT_OBJECT_0)
        TerminateProcess(pi.hProcess, DWORD(-1));
    else
        GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return int(code);
}

bool exists(const std::string& path) {
    return GetFileAttributesW(wide_from_utf8(path).c_str()) != INVALID_FILE_ATTRIBUTES;
}

std::string entry(const char* value) {
    return read_registry_string(HKEY_CURRENT_USER, "Software\\re-nfsu-test\\Uninstall", value);
}

// Every file and folder below dir, deepest first.
void remove_tree(const std::string& dir) {
    for (const DirEntry& e : list_directory(dir)) {
        const std::string path = path_join(dir, e.name);
        if (e.is_dir)
            remove_tree(path);
        else
            remove_file(path);
    }
    remove_directory(dir);
}

constexpr const char* kPrograms[] = {"nfsu.exe",    "re-nfsu-launcher.exe", "re-nfsu-setup.exe",
                                     "LICENSE.txt", "NOTICE.txt",           "THIRD_PARTY.txt"};

// The places of one run below a temp folder, and the command lines of the setup for them.
struct Places {
    explicit Places(const TempFolder& folder)
        : root(folder.file(std::string("root ") + kForeignName)),
          game(folder.file(std::string("game ") + kForeignName)),
          app(path_join(root, "app")),
          link(path_join(root, "startmenu\\re-nfsu\\re-nfsu.lnk")),
          desktop(path_join(root, "desktop\\re-nfsu.lnk")),
          setup(std::string("\"") + NFSU_SETUP_EXE + "\" /S"),
          test_root(" /testroot \"" + root + "\"") {}

    std::string root, game, app, link, desktop, setup, test_root;

    std::string install() const { return setup + " /game \"" + game + "\" /desktop" + test_root; }
};

// A game folder that passes the check of the setup: the required files, one word each.
void make_stub_game(const std::string& game) {
    make_directory(game);
    for (const char* rel : required_game_files()) {
        const std::string name = rel;
        for (size_t at = name.find('\\'); at != std::string::npos; at = name.find('\\', at + 1))
            make_directory(path_join(game, name.substr(0, at)));
        write_text_file(path_join(game, name), "stub");
    }
}

void install_and_uninstall(const Places& at) {
    check(run(at.setup + " /game \"" + at.root + "\"" + at.test_root) == 3,
          "installer: folder without the game gives 3");
    check(!exists(at.app), "installer: nothing is created for a folder without the game");

    check(run(at.install()) == 0, "installer: /S /game installs");
    for (const std::string& name : kPrograms) check(exists(path_join(at.app, name)), "installer: installed " + name);
    check(read_file(path_join(at.app, "nfsu.exe")) == read_file(NFSU_APP_EXE), "installer: nfsu.exe is the built one");
    check(exists(at.link) && exists(at.desktop), "installer: Start menu and desktop shortcut");
    check(entry("GameDir") == at.game, "installer: the entry remembers the game folder");

    check(run(at.setup + " /uninstall" + at.test_root) == 0, "installer: /S /uninstall");
    check(!exists(at.app) && !exists(at.link) && !exists(at.desktop), "installer: uninstall leaves no file");
    check(entry("GameDir").empty(), "installer: uninstall removes the entry");
}

// With the command the Apps entry names (the installed copy removes itself) and a file of the player.
void uninstall_by_entry(const Places& at) {
    check(run(at.install()) == 0, "installer: installs a second time");
    write_text_file(path_join(at.app, "nfsu.ini"), "language=english\n");
    const std::string quiet = entry("QuietUninstallString");
    check(!quiet.empty() && run(quiet) == 0, "installer: QuietUninstallString runs");
    const std::string copy = path_join(at.app, "re-nfsu-setup.exe");
    // A cmd deletes it after the end, about 1 s later when idle and up to a minute on a busy machine.
    for (int i = 0; i < 700 && exists(copy); ++i) Sleep(100);
    for (const std::string& name : kPrograms) check(!exists(path_join(at.app, name)), "installer: removed " + name);
    check(exists(path_join(at.app, "nfsu.ini")), "installer: settings of the player stay");
}

NFSU_TEST(installer_silent_install_and_uninstall) {
    // One at a time: the test entry in the registry is the same for every checkout on this machine.
    HANDLE lock = CreateMutexA(nullptr, FALSE, "re-nfsu-installer-test");
    WaitForSingleObject(lock, 3 * kRunMs);

    const TempFolder folder("nfsu_installer");
    const Places at(folder);
    remove_tree(at.root);
    remove_tree(at.game);
    make_directory(at.root);
    make_stub_game(at.game);

    // The setup writes its log to %TEMP%: keep that in the test folder too.
    wchar_t tmp[MAX_PATH] = {};
    GetEnvironmentVariableW(L"TMP", tmp, MAX_PATH);
    SetEnvironmentVariableW(L"TMP", wide_from_utf8(folder.path()).c_str());

    install_and_uninstall(at);
    uninstall_by_entry(at);
    bool untouched = true;
    for (const char* rel : required_game_files()) untouched = untouched && exists(path_join(at.game, rel));
    check(untouched, "installer: game untouched");

    SetEnvironmentVariableW(L"TMP", tmp);
    remove_tree(at.root);
    remove_tree(at.game);
    remove_file(folder.file("re-nfsu-setup.log"));
    ReleaseMutex(lock);
    CloseHandle(lock);
}

}  // namespace
}  // namespace nfsu::test
