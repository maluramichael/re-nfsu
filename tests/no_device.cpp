#include "no_device.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>

#ifdef __APPLE__
#include <crt_externs.h>
#endif

#include "core/file.h"
#include "gfx/device.h"

namespace nfsu::test {
namespace {

std::vector<std::string>& skipped_names() {
    static std::vector<std::string> names;
    return names;
}

// Läuft nach main, also nachdem test_main die Datei geschrieben hat.
void rewrite_results() {
    std::printf("Ohne D3D9-Gerät übersprungen: %zu Fälle\n", skipped_names().size());
#ifdef _WIN32
    const int argc = __argc;
    char** const argv = __argv;
#else
    const int argc = *_NSGetArgc();
    char** const argv = *_NSGetArgv();
#endif
    if (argc > 2 && *argv[2]) return;  // Lauf mit Filter schreibt keine Datei, dort läge eine alte
    const std::string path = path_join(exe_directory(), "test-results.json");
    std::string json;
    if (file_exists(path)) {
        const std::vector<uint8_t> bytes = read_file(path);
        json = mark_skipped(std::string(bytes.begin(), bytes.end()), skipped_names());
    }
    if (json.empty())
        std::remove(path.c_str());  // lieber kein Ergebnis als eines, das als voller Lauf zählt
    else
        std::ofstream(path, std::ios::binary) << json;
}

}  // namespace

std::string mark_skipped(std::string json, const std::vector<std::string>& names) {
    for (const std::string& name : names) {
        const std::string entry = "\n    \"" + name + "\": ";
        size_t at = json.find(entry);
        if (at == std::string::npos) return {};
        if (json.compare(at + entry.size(), 4, "true") != 0) continue;
        size_t end = at + entry.size() + 4;
        if (end < json.size() && json[end] == ',')
            ++end;
        else if (json[at - 1] == ',')
            --at;
        json.erase(at, end - at);
        const std::string list = "\"skipped\": [";
        size_t into = json.find(list);
        if (into == std::string::npos) return {};
        into += list.size();
        const bool more = json.compare(into, 6, "\n    \"") == 0;
        json.insert(into, "\n    \"" + name + (more ? "\"," : "\""));
    }
    return json;
}

void run_unless_no_device(const char* name, re::test::TestFn body, const std::string& game_dir) {
    try {
        body(game_dir);
    } catch (const NoDeviceError& e) {
        std::printf("     %s übersprungen, kein D3D9-Gerät (%s)\n", name, e.what());
        std::vector<std::string>& names = skipped_names();
        if (names.empty()) std::atexit(rewrite_results);
        // Im Leck-Build läuft der Fall zweimal.
        if (std::find(names.begin(), names.end(), name) == names.end()) names.emplace_back(name);
    }
}

}  // namespace nfsu::test
