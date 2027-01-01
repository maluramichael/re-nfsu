#include "installer.h"

#include <windows.h>
#include <objbase.h>
#include <shlobj.h>

#include <vector>

#include "config/game_folder.h"
#include "core/wide_text_win32.h"
#include "nfsu_version.h"
#include "resource.h"

namespace nfsu::setup {
namespace {

const wchar_t kEngineName[] = L"nfsu.exe";
const wchar_t kLauncherName[] = L"re-nfsu-launcher.exe";
const wchar_t kSetupName[] = L"re-nfsu-setup.exe";
const wchar_t* const kLegalNames[] = {L"LICENSE.txt", L"NOTICE.txt", L"THIRD_PARTY.txt"};  // IDR_*, same order
const wchar_t kLinkName[] = L"re-nfsu.lnk";                                                // zeigt auf den Launcher
const wchar_t kTestKey[] = L"Software\\re-nfsu-test";

std::wstring folder(int csidl) {
    wchar_t buf[MAX_PATH] = {};
    if (FAILED(SHGetFolderPathW(nullptr, csidl | CSIDL_FLAG_CREATE, nullptr, SHGFP_TYPE_CURRENT, buf))) return L"";
    return buf;
}

std::wstring self_path() {
    wchar_t buf[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, buf, MAX_PATH);
    return buf;
}

bool exists(const std::wstring& p) {
    return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES;
}

bool make_directory(const std::wstring& dir) {
    return SHCreateDirectoryExW(nullptr, dir.c_str(), nullptr) == ERROR_SUCCESS || exists(dir);
}

bool write_payload(int id, const std::wstring& path) {
    HRSRC res = FindResourceW(nullptr, MAKEINTRESOURCEW(id), MAKEINTRESOURCEW(10));  // RT_RCDATA
    HGLOBAL h = res ? LoadResource(nullptr, res) : nullptr;
    const void* data = h ? LockResource(h) : nullptr;
    const DWORD size = res ? SizeofResource(nullptr, res) : 0;
    if (!data || !size) return false;
    HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    const bool ok = WriteFile(f, data, size, &written, nullptr) && written == size;
    CloseHandle(f);
    return ok;
}

bool make_link(const std::wstring& link, const std::wstring& target, const std::wstring& workdir) {
    IShellLinkW* sl = nullptr;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW,
                                reinterpret_cast<void**>(&sl))))
        return false;
    sl->SetPath(target.c_str());
    sl->SetWorkingDirectory(workdir.c_str());
    sl->SetIconLocation(target.c_str(), 0);  // eigenes Icon (app/nfsu.ico), nicht das des Originals
    sl->SetDescription(L"Need for Speed Underground (re-nfsu)");
    IPersistFile* file = nullptr;
    const bool ok = SUCCEEDED(sl->QueryInterface(IID_IPersistFile, reinterpret_cast<void**>(&file))) &&
                    SUCCEEDED(file->Save(link.c_str(), TRUE));
    if (file) file->Release();
    sl->Release();
    return ok;
}

void reg_set(HKEY key, const wchar_t* name, const std::wstring& value) {
    RegSetValueExW(key, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()),
                   // NOLINTNEXTLINE(bugprone-misplaced-widening-cast): 32 Bit, size_t und DWORD sind gleich breit
                   DWORD((value.size() + 1) * sizeof(wchar_t)));
}

void reg_set(HKEY key, const wchar_t* name, DWORD value) {
    RegSetValueExW(key, name, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&value), sizeof(value));
}

std::wstring setup_copy(const Layout& layout) {
    return layout.install_dir + L"\\" + kSetupName;
}

bool running_from_copy(const Layout& layout) {
    return lstrcmpiW(self_path().c_str(), setup_copy(layout).c_str()) == 0;
}

}  // namespace

Layout user_layout() {
    Layout l;
    l.install_dir = folder(CSIDL_LOCAL_APPDATA) + L"\\Programs\\re-nfsu";
    l.start_menu_dir = folder(CSIDL_PROGRAMS) + L"\\re-nfsu";
    l.desktop_dir = folder(CSIDL_DESKTOPDIRECTORY);
    l.apps_key = wide_from_utf8(kAppsKey);
    return l;
}

Layout test_layout(const std::wstring& root) {
    Layout l;
    l.install_dir = root + L"\\app";
    l.start_menu_dir = root + L"\\startmenu\\re-nfsu";
    l.desktop_dir = root + L"\\desktop";
    l.apps_key = std::wstring(kTestKey) + L"\\Uninstall";
    l.uninstall_args = L" /testroot \"" + root + L"\"";
    return l;
}

std::wstring engine_path(const Layout& layout) {
    return layout.install_dir + L"\\" + kEngineName;
}

std::wstring launcher_path(const Layout& layout) {
    return layout.install_dir + L"\\" + kLauncherName;
}

bool is_installed(const Layout& layout) {
    return exists(engine_path(layout));
}

bool install(const Layout& layout, const std::wstring& game_dir, bool desktop, std::wstring& error) {
    const std::wstring& dir = layout.install_dir;
    if (!make_directory(dir)) {
        error = L"Could not create the folder " + dir + L".";
        return false;
    }
    const std::wstring engine = engine_path(layout), launcher = launcher_path(layout);
    if (!write_payload(IDR_ENGINE, engine) || !write_payload(IDR_LAUNCHER, launcher)) {
        error = L"Could not write to " + dir + L". Is the game or the launcher still running?";
        return false;
    }
    if (!write_payload(IDR_LICENSE, dir + L"\\" + kLegalNames[0]) ||
        !write_payload(IDR_NOTICE, dir + L"\\" + kLegalNames[1]) ||
        !write_payload(IDR_THIRD_PARTY, dir + L"\\" + kLegalNames[2])) {
        error = L"Could not write the license files to " + dir + L".";
        return false;
    }
    // Kopie des Setups zum Deinstallieren. Läuft das Setup schon von dort, bleibt es.
    const std::wstring setup = setup_copy(layout);
    if (!running_from_copy(layout) && !CopyFileW(self_path().c_str(), setup.c_str(), FALSE)) {
        error = L"Could not write " + setup + L".";
        return false;
    }
    if (!make_directory(layout.start_menu_dir) ||
        !make_link(layout.start_menu_dir + L"\\" + kLinkName, launcher, dir)) {
        error = L"Could not create the Start menu shortcut.";
        return false;
    }
    if (desktop &&
        (!make_directory(layout.desktop_dir) || !make_link(layout.desktop_dir + L"\\" + kLinkName, launcher, dir))) {
        error = L"Could not create the desktop shortcut.";
        return false;
    }
    HKEY key;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, layout.apps_key.c_str(), 0, nullptr, 0, KEY_WRITE, nullptr, &key, nullptr) !=
        ERROR_SUCCESS) {
        error = L"Could not write the Apps entry.";
        return false;
    }
    reg_set(key, L"DisplayName", L"re-nfsu");
    reg_set(key, L"DisplayVersion", wide_from_utf8(NFSU_VERSION));
    reg_set(key, L"Publisher", L"re-nfsu");
    reg_set(key, L"DisplayIcon", engine);
    reg_set(key, L"InstallLocation", dir);
    reg_set(key, L"UninstallString", L"\"" + setup + L"\" /uninstall" + layout.uninstall_args);
    reg_set(key, L"QuietUninstallString", L"\"" + setup + L"\" /S /uninstall" + layout.uninstall_args);
    reg_set(key, wide_from_utf8(kAppsGameDirValue).c_str(), game_dir);
    reg_set(key, L"NoModify", 1);
    reg_set(key, L"NoRepair", 1);
    RegCloseKey(key);
    return true;
}

bool uninstall(const Layout& layout, std::wstring& error) {
    const std::wstring& dir = layout.install_dir;
    for (const wchar_t* name : {kEngineName, kLauncherName}) {
        const std::wstring exe = dir + L"\\" + name;
        if (exists(exe) && !DeleteFileW(exe.c_str())) {
            error = L"Could not remove " + exe + L". Is the game or the launcher still running?";
            return false;
        }
    }
    for (const wchar_t* log : {L"nfsu.log", L"launcher.log"}) DeleteFileW((dir + L"\\" + log).c_str());
    for (const wchar_t* legal : kLegalNames) DeleteFileW((dir + L"\\" + legal).c_str());
    DeleteFileW((layout.start_menu_dir + L"\\" + kLinkName).c_str());
    RemoveDirectoryW(layout.start_menu_dir.c_str());
    DeleteFileW((layout.desktop_dir + L"\\" + kLinkName).c_str());
    RegDeleteKeyW(HKEY_CURRENT_USER, layout.apps_key.c_str());
    if (!layout.uninstall_args.empty()) RegDeleteKeyW(HKEY_CURRENT_USER, kTestKey);  // nur wenn leer
    if (!running_from_copy(layout)) {
        DeleteFileW(setup_copy(layout).c_str());
        RemoveDirectoryW(dir.c_str());
    }
    return true;
}

void remove_own_copy(const Layout& layout) {
    if (!running_from_copy(layout)) return;
    // A running program cannot delete itself, so a cmd does it after the end. It tries again about once a
    // second for a minute: on a busy machine the process can still run at the first try. rd without /s keeps
    // the folder when settings or saves are in it.
    const std::wstring copy = L"\"" + setup_copy(layout) + L"\"";
    const std::wstring command = L"cmd.exe /c (for /l %i in (1,1,60) do @if exist " + copy +
                                 L" (ping -n 2 127.0.0.1 >nul & del /f /q " + copy + L")) & rd \"" +
                                 layout.install_dir + L"\"";
    std::vector<wchar_t> line(command.begin(), command.end());
    line.push_back(0);
    STARTUPINFOW si = {};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi = {};
    // Working directory outside the folder, else cmd holds it open.
    wchar_t system[MAX_PATH] = {};
    GetSystemDirectoryW(system, MAX_PATH);
    if (CreateProcessW(nullptr, line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, system, &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
}

}  // namespace nfsu::setup
