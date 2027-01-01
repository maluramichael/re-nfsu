#include "no_device.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <optional>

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
    std::printf("Skipped without a graphics device: %zu cases\n", skipped_names().size());
#ifdef _WIN32
    if (__argc > 2 && *__argv[2]) return;  // Lauf mit Filter schreibt keine Datei, dort läge eine alte
#elif defined(__APPLE__)
    const int argc = *_NSGetArgc();
    char** const argv = *_NSGetArgv();
    if (argc > 2 && *argv[2]) return;
#else
    const std::optional<std::string> cmdline = read_text_file("/proc/self/cmdline");
    if (!cmdline || cmdline_has_filter_argument(*cmdline)) return;
#endif
    try {
        const std::string path = path_join(exe_directory(), "test-results.json");
        std::string json;
        if (file_exists(path)) {
            const std::optional<std::string> text = read_text_file(path);
            if (!text) return;
            json = mark_skipped(*text, skipped_names());
        }
        if (json.empty())
            remove_file(path);  // lieber kein Ergebnis als eines, das als voller Lauf zählt
        else
            write_text_file(path, json);
    } catch (...) {
        std::puts("test-results.json not updated");  // never let an exception escape atexit
    }
}

}  // namespace

bool cmdline_has_filter_argument(const std::string& cmdline) {
    const size_t first = cmdline.find('\0');
    if (first == std::string::npos) return false;
    const size_t second = cmdline.find('\0', first + 1);
    if (second == std::string::npos) return false;
    return second + 1 < cmdline.size() && cmdline[second + 1] != '\0';
}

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
        body(utf8_argument(game_dir));  // argv of the test program
    } catch (const NoDeviceError& e) {
        std::printf("     %s skipped, no graphics device (%s)\n", name, e.what());
        std::vector<std::string>& names = skipped_names();
        if (names.empty()) std::atexit(rewrite_results);
        // Im Leck-Build läuft der Fall zweimal.
        if (std::find(names.begin(), names.end(), name) == names.end()) names.emplace_back(name);
    }
}

}  // namespace nfsu::test
