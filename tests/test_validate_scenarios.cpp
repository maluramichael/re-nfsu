// Die Szenarien aus validate/scenarios als Testfälle (re-playbook HANDBUCH.md Abschnitt 16): nfsu_validate führt
// jedes offscreen aus (Strecke laden, Kamera, Bilder, "expect"-Zeilen), der Fall besteht bei Exit 0. Der
// Kindprozess erbt die Speichergrenze des Testprogramms. Ohne D3D9-Gerät endet er mit kExitNoDevice, der Fall gilt
// dann als übersprungen (no_device.h).
#include "platform/os.h"

#include <filesystem>
#include <string>

#include "check.h"
#include "core/file.h"
#include "core/wide_text_win32.h"
#include "gfx/device.h"

namespace nfsu::test {
namespace {

void run_scenario(const std::string& game_dir, const std::string& name) {
    const std::string exe = path_join(exe_directory(), "nfsu_validate.exe");
    std::string source = __FILE__;  // liegt beim Bauen neben validate/
    source = source.substr(0, source.find_last_of("\\/"));
    source = source.substr(0, source.find_last_of("\\/")) + "/validate/scenarios/" + name + ".txt";
    const std::string temp = std::filesystem::temp_directory_path().u8string();
    const std::string command = "\"" + exe + "\" -data \"" + game_dir + "\" --scenario \"" + source + "\" --out \"" +
                                path_join(temp, "nfsu_test_scenarios") + "\"";
    std::wstring line = wide_from_utf8(command);

    STARTUPINFOW si = {sizeof(si)};
    PROCESS_INFORMATION pi = {};
    if (!CreateProcessW(nullptr, line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        check(false, name + ": nfsu_validate.exe lässt sich nicht starten");
        return;
    }
    DWORD code = 1;
    const bool finished = WaitForSingleObject(pi.hProcess, 180000) == WAIT_OBJECT_0;
    if (!finished) TerminateProcess(pi.hProcess, 1);
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    if (code == kExitNoDevice) throw NoDeviceError("nfsu_validate bekam kein Gerät");
    check(finished && code == 0, name + ": Szenario läuft durch (Exit " + std::to_string(code) + ")");
}

}  // namespace

NFSU_TEST_DATA(validate_scenario_race_start_1001) {
    run_scenario(game_dir, "rennstart_1001");
}
NFSU_TEST_DATA(validate_scenario_sprint_1102) {
    run_scenario(game_dir, "sprint_1102_fahrt");
}
NFSU_TEST_DATA(validate_scenario_drag_1301) {
    run_scenario(game_dir, "drag_1301");
}

}  // namespace nfsu::test
