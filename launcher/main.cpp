// re-nfsu-launcher.exe: the launcher of anvil with the controls of nfsu_launcher.h. Play writes what was
// changed to nfsu.ini beside the program and starts nfsu.exe; game folder and workshop switches go to launcher.ini.
// Switches for runs without a mouse (docs/launcher.md): -data, -config <folder>, -set <id>=<value>, -save, -play,
// -tab <page or number>, -shot <png>, -quit, -background, -size WxH, -scale N.
#ifdef _WIN32
#include <windows.h>

#include <cstdlib>
#endif
#include <string>
#include <vector>

#include "core/file.h"
#include "core/log.h"
#include "nfsu_launcher.h"
#include "re/os.h"

#ifdef _WIN32
#pragma comment(linker,                                                                        \
                "/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' " \
                "version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")
#endif

namespace {

int launcher_main(int argc, char** argv) {
    re::set_command_line(argc, argv);
    const std::vector<std::string> arguments = re::command_line();
    // launcher.log beside the program, with -config beside the ini files named there.
    std::string log_folder = nfsu::exe_directory();
    for (size_t i = 0; i + 1 < arguments.size(); ++i)
        if (arguments[i] == "-config") log_folder = arguments[i + 1];
    nfsu::log_open(nfsu::path_join(log_folder, "launcher.log"));
    nfsu::launcher::View view(nfsu::launcher::theme());
    nfsu::launcher::Launcher launcher(nfsu::launcher::info(), view);
    return re::launcher::ui::run(launcher, view, argc, argv);
}

}  // namespace

#ifdef _WIN32
// A window program: no console opens beside the launcher.
int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    return launcher_main(__argc, __argv);
}
#else
int main(int argc, char** argv) {
    return launcher_main(argc, argv);
}
#endif
