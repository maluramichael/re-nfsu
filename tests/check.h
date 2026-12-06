#pragma once
// Minimaler Testrahmen: Jede tests/test_*.cpp registriert Fälle mit NFSU_TEST(name) { ... }
// und prüft mit check(bedingung, text). Fälle bekommen das Spielverzeichnis als Argument.
// Fälle, die Spieldaten brauchen, heißen NFSU_TEST_DATA(name): ohne Spieldaten (GitHub-Build) werden sie als
// übersprungen gemeldet (re-playbook HANDBUCH.md Abschnitt 13).
#include <string>
#include <vector>

namespace nfsu::test {

using TestFn = void (*)(const std::string& game_dir);

struct Registry {
    struct Entry {
        const char* name;
        TestFn fn;
        bool needs_data;
    };
    static std::vector<Entry>& all() {
        static std::vector<Entry> entries;
        return entries;
    }
};

struct Registrar {
    Registrar(const char* name, TestFn fn, bool needs_data = false) { Registry::all().push_back({name, fn, needs_data}); }
};

void check(bool ok, const std::string& what);

}  // namespace nfsu::test

#define NFSU_TEST_CASE(name, needs_data)                                              static void name(const std::string& game_dir);                                   static ::nfsu::test::Registrar name##_registrar(#name, &name, needs_data);       static void name([[maybe_unused]] const std::string& game_dir)
#define NFSU_TEST(name) NFSU_TEST_CASE(name, false)
#define NFSU_TEST_DATA(name) NFSU_TEST_CASE(name, true)
