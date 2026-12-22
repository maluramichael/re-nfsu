// Folder for data, settings and saves when the program runs from a macOS app (core/file.h, docs/macos.md).
#ifndef _WIN32
#include <filesystem>
#include <fstream>
#include <string>

#include "check.h"
#include "core/file.h"

using namespace nfsu;
using nfsu::test::check;

NFSU_TEST(app_bundle_directories) {
    check(program_directory_for("/x/nfsu", "/home") == "/x/nfsu", "no bundle: folder of the program");

    const std::filesystem::path root = std::filesystem::temp_directory_path() / "nfsu-bundle-test";
    const std::filesystem::path marker = root / "Global/GLOBALB.BUN";
    std::filesystem::create_directories(root / "Global");
    std::filesystem::remove(marker);
    const std::string exe = (root / "NFSU.app/Contents/MacOS").string();
    check(program_directory_for(exe, "/home") == "/home/Games/nfsu", "no game beside the app: ~/Games/nfsu");
    std::ofstream(marker) << "x";
    check(program_directory_for(exe, "/home") == root.string(), "game beside the app: that folder");
    std::filesystem::remove(marker);
    std::filesystem::remove(root / "Global");
    std::filesystem::remove(root);
}
#endif
