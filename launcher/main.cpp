// re-nfsu-launcher.exe: the launcher of anvil ("Big Box") with the controls of nfsu_launcher.h. Play writes what was
// changed to nfsu.ini beside the program and starts nfsu.exe; game folder and workshop switches go to launcher.ini.
// Switches for runs without a mouse (docs/launcher.md): -data, -config <folder>, -set <id>=<value>, -save, -play,
// -tab <page or number>, -shot <png>, -quit, -background, -size WxH, -scale N.
#include <windows.h>

#include <cstdlib>
#include <string>

#include "core/file.h"
#include "core/log.h"
#include "nfsu_launcher.h"

#pragma comment(linker,                                                                        \
                "/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' " \
                "version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

// A window program: no console opens beside the launcher.
int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    // launcher.log beside the program, with -config beside the ini files named there.
    std::string log_folder = nfsu::exe_directory();
    for (int i = 1; i + 1 < __argc; ++i)
        if (std::string(__argv[i]) == "-config") log_folder = __argv[i + 1];
    nfsu::log_open(nfsu::path_join(log_folder, "launcher.log"));
    nfsu::launcher::View view(nfsu::launcher::theme());
    nfsu::launcher::Launcher launcher(nfsu::launcher::info(), view);
    return re::launcher::ui::run(launcher, view, __argc, __argv);
}
