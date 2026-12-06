// nfsu_test.exe <spielverzeichnis> [filter]: führt alle registrierten Fälle aus (optional nur Namen mit filter).
#include <cstdio>
#include <exception>
#include <map>
#include <string>
#include <vector>

#include "check.h"
#include "core/file.h"
#include "mem_limit.h"

namespace nfsu::test {
namespace {
int g_failures = 0;
int failures() { return g_failures; }
}

void check(bool ok, const std::string& what) {
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
    if (!ok) ++g_failures;
}

}  // namespace nfsu::test

namespace {

// test-results.json neben der Exe, Eingabe für tools/progress.py (nur Läufe ohne Filter).
void write_results(const std::map<std::string, bool>& cases, const std::vector<std::string>& skipped, int failures) {
    const std::string path = nfsu::path_join(nfsu::exe_directory(), "test-results.json");
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return;
    std::fprintf(f, "{\"failures\": %d, \"cases\": {", failures);
    const char* sep = "";
    for (const auto& c : cases) {
        std::fprintf(f, "%s\"%s\": %s", sep, c.first.c_str(), c.second ? "true" : "false");
        sep = ", ";
    }
    std::fprintf(f, "}, \"skipped\": [");
    sep = "";
    for (const std::string& name : skipped) {
        std::fprintf(f, "%s\"%s\"", sep, name.c_str());
        sep = ", ";
    }
    std::fprintf(f, "], \"progress\": {}}\n");
    std::fclose(f);
}

}  // namespace

int main(int argc, char** argv) {
    limit_test_memory();  // harte Speichergrenze, gilt auch für Kindprozesse (Handbuch 18)
    using namespace nfsu::test;
    const std::string game = argc > 1 ? argv[1] : ".local/game";
    const std::string filter = argc > 2 ? argv[2] : "";
    // Eine Pflichtdatei entscheidet, ob es Spieldaten gibt (GitHub-Build: leerer Ordner).
    const bool have_data = nfsu::file_exists(nfsu::path_join(game, "Global/GlobalB.lzc"));
    std::map<std::string, bool> cases;
    std::vector<std::string> skipped;
    for (const Registry::Entry& e : Registry::all()) {
        if (!filter.empty() && std::string(e.name).find(filter) == std::string::npos) continue;
        if (e.needs_data && !have_data) {
            skipped.push_back(e.name);
            continue;
        }
        std::printf("== %s\n", e.name);
        const int before = failures();
        try {
            e.fn(game);
        } catch (const std::exception& ex) {
            check(false, std::string(e.name) + ": Ausnahme: " + ex.what());
        }
        cases[e.name] = failures() == before;
    }
    if (filter.empty()) write_results(cases, skipped, failures());
    if (!skipped.empty()) std::printf("%u Fälle ohne Spieldaten übersprungen\n", unsigned(skipped.size()));
    std::printf("%s (%d Fehler)\n", failures() ? "FEHLGESCHLAGEN" : "BESTANDEN", failures());
    return failures() ? 1 : 0;
}
