// nfsu_test.exe <spielverzeichnis> [filter]: führt alle registrierten Fälle aus (optional nur Namen mit filter).
#include <cstdio>
#include <exception>
#include <string>

#include "check.h"
#include "mem_limit.h"

namespace nfsu::test {
namespace {
int g_failures = 0;
}

void check(bool ok, const std::string& what) {
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
    if (!ok) ++g_failures;
}

}  // namespace nfsu::test

int main(int argc, char** argv) {
    limit_test_memory();  // harte Speichergrenze, gilt auch für Kindprozesse (Handbuch 18)
    using namespace nfsu::test;
    const std::string game = argc > 1 ? argv[1] : ".local/game";
    const std::string filter = argc > 2 ? argv[2] : "";
    for (const Registry::Entry& e : Registry::all()) {
        if (!filter.empty() && std::string(e.name).find(filter) == std::string::npos) continue;
        std::printf("== %s\n", e.name);
        try {
            e.fn(game);
        } catch (const std::exception& ex) {
            check(false, std::string(e.name) + ": Ausnahme: " + ex.what());
        }
    }
    std::printf("%s (%d Fehler)\n", g_failures ? "FEHLGESCHLAGEN" : "BESTANDEN", g_failures);
    return g_failures ? 1 : 0;
}
