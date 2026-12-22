// -autopilot-from <n> (app/autopilot_snapshot.h): der Schnappschuss "vor Event n" wird zum Profil "Autopilot".
#ifndef _WIN32
#include <unistd.h>
#endif

#include "../app/autopilot_snapshot.h"
#include "check.h"
#include "temp_folder.h"

namespace nfsu::test {

NFSU_TEST(autopilot_snapshot_restore) {
    const TempFolder dir("nfsu_test_snapshot");
    const std::string snapshots = dir.file("snapshots");
    make_directory(snapshots);
    const std::string before = path_join(snapshots, "before-23.txt");
    {
        std::ofstream f(before, std::ios::binary);
        f << "Stand vor Event 23";
    }
    nfsu::app::Options o;
    o.profile_dir = dir.path();
    nfsu::app::restore_snapshot(o);  // ohne -autopilot-from nichts
    check(dir.read("profiles.txt").empty(), "ohne -autopilot-from bleibt alles wie es ist");

    o.autopilot_from = 23;
    nfsu::app::restore_snapshot(o);
    check(dir.read("profile-Autopilot.txt") == "Stand vor Event 23", "Schnappschuss wird das Profil Autopilot");
    check(dir.read("profiles.txt") == "Autopilot\n", "Profilliste nennt nur Autopilot");

    o.autopilot_from = 24;
    bool refused = false;
    try {
        nfsu::app::restore_snapshot(o);
    } catch (const std::exception& e) {
        refused = std::string(e.what()).find("before-24") != std::string::npos;
    }
    check(refused, "fehlender Schnappschuss: Fehler mit Dateiname");
    remove_file(before);
#ifdef _WIN32
    RemoveDirectoryA(snapshots.c_str());
#else
    rmdir(snapshots.c_str());
#endif
}

}  // namespace nfsu::test
