#include "autopilot_snapshot.h"

#include <fstream>
#include <stdexcept>

#include "core/file.h"
#include "core/log.h"

namespace nfsu::app {

void restore_snapshot(const Options& options) {
    if (!options.autopilot_from) return;
    const std::string n = std::to_string(options.autopilot_from);
    const std::string from = path_join(path_join(options.profile_dir, "snapshots"), "before-" + n + ".txt");
    make_directory(options.profile_dir);
    if (!copy_file(from, path_join(options.profile_dir, "profile-Autopilot.txt"), true))
        throw std::runtime_error("-autopilot-from " + n + ": no snapshot " + from +
                                 ", drive a run up to that event first");
    std::ofstream list(path_join(options.profile_dir, "profiles.txt"), std::ios::binary);
    list << "Autopilot\n";
    log_line("Autopilot: beginnt mit dem Spielstand vor Event %s", n.c_str());
}

}  // namespace nfsu::app
