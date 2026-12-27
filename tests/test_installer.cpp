// The built setup, run silently: `/S /game` and `/S /uninstall` with `/testroot` (docs/installer.md). Everything goes
// below a temp folder and HKCU\Software\re-nfsu-test; Start menu, desktop, Apps and a real installation are not
// touched. The game folder is made of stubs, the setup only looks whether the required files are there.
#include <string>
#include <vector>

#include "check.h"
#include "config/game_folder.h"
#include "core/file.h"
#include "platform/os.h"
#include "temp_folder.h"

namespace nfsu::test {
namespace {

constexpr DWORD kRunMs = 60000;
const char kEntry[] = "Software\\re-nfsu-test\\Uninstall";

// Exit code of the command line; -1 if it did not start or did not end in time (then it is ended).
int run(std::string line) {
    STARTUPINFOA si = {sizeof(si)};
    PROCESS_INFORMATION pi = {};
    if (!CreateProcessA(nullptr, line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi))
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
    return GetFileAttributesA(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

std::string entry(const char* value) {
    return read_registry_string(HKEY_CURRENT_USER, kEntry, value);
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

NFSU_TEST(installer_silent_install_and_uninstall) {
    // One at a time: the test entry in the registry is the same for every checkout on this machine.
    HANDLE lock = CreateMutexA(nullptr, FALSE, "re-nfsu-installer-test");
    WaitForSingleObject(lock, 3 * kRunMs);

    const TempFolder folder("nfsu_installer");
    const std::string root = folder.file("root"), game = folder.file("game"), app = path_join(root, "app");
    remove_tree(root);
    remove_tree(game);
    make_directory(root);
    make_directory(game);
    for (const char* rel : required_game_files()) {
        const std::string name = rel, path = path_join(game, name);
        for (size_t at = name.find('\\'); at != std::string::npos; at = name.find('\\', at + 1))
            make_directory(path_join(game, name.substr(0, at)));
        write_text_file(path, "stub");
    }

    // The setup writes its log to %TEMP%: keep that in the test folder too.
    char tmp[MAX_PATH] = {};
    GetEnvironmentVariableA("TMP", tmp, MAX_PATH);
    SetEnvironmentVariableA("TMP", folder.path().c_str());

    const std::string setup = std::string("\"") + NFSU_SETUP_EXE + "\" /S";
    const std::string test_root = " /testroot \"" + root + "\"";
    const std::string install = setup + " /game \"" + game + "\" /desktop" + test_root;
    const std::string link = path_join(root, "startmenu\\re-nfsu\\re-nfsu.lnk");
    const std::string desktop = path_join(root, "desktop\\re-nfsu.lnk");
    const std::vector<std::string> programs = {"nfsu.exe", "re-nfsu-launcher.exe", "re-nfsu-setup.exe", "LICENSE.txt",
                                               "NOTICE.txt"};

    check(run(setup + " /game \"" + root + "\"" + test_root) == 3, "installer: folder without the game gives 3");
    check(!exists(app), "installer: nothing is created for a folder without the game");

    check(run(install) == 0, "installer: /S /game installs");
    for (const std::string& name : programs) check(exists(path_join(app, name)), "installer: installed " + name);
    check(read_file(path_join(app, "nfsu.exe")) == read_file(NFSU_APP_EXE), "installer: nfsu.exe is the built one");
    check(exists(link) && exists(desktop), "installer: Start menu and desktop shortcut");
    check(entry("GameDir") == game, "installer: the entry remembers the game folder");

    check(run(setup + " /uninstall" + test_root) == 0, "installer: /S /uninstall");
    check(!exists(app) && !exists(link) && !exists(desktop), "installer: uninstall leaves no file");
    check(entry("GameDir").empty(), "installer: uninstall removes the entry");

    // Again, now with the command the Apps entry names (the installed copy removes itself) and a file of the player.
    check(run(install) == 0, "installer: installs a second time");
    write_text_file(path_join(app, "nfsu.ini"), "language=english\n");
    const std::string quiet = entry("QuietUninstallString");
    check(!quiet.empty() && run(quiet) == 0, "installer: QuietUninstallString runs");
    const std::string copy = path_join(app, "re-nfsu-setup.exe");
    for (int i = 0; i < 100 && exists(copy); ++i) Sleep(100);  // a cmd deletes it about 2 s after the end
    for (const std::string& name : programs) check(!exists(path_join(app, name)), "installer: removed " + name);
    check(exists(path_join(app, "nfsu.ini")), "installer: settings of the player stay");

    for (const char* rel : required_game_files()) check(exists(path_join(game, rel)), "installer: game untouched");

    SetEnvironmentVariableA("TMP", tmp);
    remove_tree(root);
    remove_tree(game);
    remove_file(folder.file("re-nfsu-setup.log"));
    ReleaseMutex(lock);
    CloseHandle(lock);
}

}  // namespace
}  // namespace nfsu::test
