// DrivenGame with window messages (F10 is a system key).
#include "core/wide_text_win32.h"
#include "driven_game.h"
#include "platform/os.h"

namespace nfsu::test {
namespace {

struct Search {
    DWORD process;
    HWND window;
};

BOOL CALLBACK match(HWND window, LPARAM param) {
    auto* search = reinterpret_cast<Search*>(param);
    DWORD process = 0;
    GetWindowThreadProcessId(window, &process);
    char name[64] = {};
    GetClassNameA(window, name, sizeof(name));  // not the title: a race renames the window
    if (process != search->process || std::string(name) != "nfsu_window") return TRUE;
    search->window = window;
    return FALSE;
}

}  // namespace

struct DrivenGame::Impl {
    PROCESS_INFORMATION process = {};
};

DrivenGame::DrivenGame(const TempFolder& folder, const std::vector<std::string>& arguments, Cheats cheats)
    : impl_(std::make_unique<Impl>()), log_path_(folder.file("nfsu.log")) {
    const std::string exe = folder.file("nfsu.exe");
    std::filesystem::copy_file(NFSU_APP_EXE, system_path(exe), std::filesystem::copy_options::overwrite_existing);
    // The log of an earlier game in this folder would answer the first waits before this one has a window.
    remove_file(log_path_);
    std::string line = "\"" + exe + "\"";
    for (const std::string& argument : arguments) line += " \"" + argument + "\"";
    std::wstring command = wide_from_utf8(line);
    STARTUPINFOW si = {sizeof(si)};
    SetEnvironmentVariableA("NFSU_MENU_TEST", cheats == Cheats::On ? "cheats" : "1");
    if (!CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si,
                        &impl_->process))
        impl_->process = {};
    SetEnvironmentVariableA("NFSU_MENU_TEST", nullptr);
}

DrivenGame::~DrivenGame() {
    const PROCESS_INFORMATION& process = impl_->process;
    if (!process.hProcess) return;
    if (running()) TerminateProcess(process.hProcess, 1);
    WaitForSingleObject(process.hProcess, 5000);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
}

bool DrivenGame::running() const {
    return impl_->process.hProcess && WaitForSingleObject(impl_->process.hProcess, 0) == WAIT_TIMEOUT;
}

void DrivenGame::send(int vk, KeyState state) const {
    Search search{impl_->process.dwProcessId, nullptr};
    EnumWindows(match, reinterpret_cast<LPARAM>(&search));
    if (!search.window) return;
    const bool system_key = vk == VK_F10;
    if (state == KeyState::Down)
        PostMessageA(search.window, system_key ? WM_SYSKEYDOWN : WM_KEYDOWN, WPARAM(vk), LPARAM(1));
    else
        PostMessageA(search.window, system_key ? WM_SYSKEYUP : WM_KEYUP, WPARAM(vk), LPARAM(0xC0000001u));
}

}  // namespace nfsu::test
