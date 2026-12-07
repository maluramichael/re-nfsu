#pragma once
// Testrahmen aus common/ (re/test.h, re-playbook HANDBUCH.md Abschnitte 13 und 27) unter den Namen des Projekts:
// Jede tests/test_*.cpp registriert Fälle mit NFSU_TEST(name) { ... } und prüft mit check(bedingung, text).
// Fälle bekommen das Spielverzeichnis als game_dir. Fälle, die Spieldaten brauchen, heißen NFSU_TEST_DATA(name):
// ohne Spieldaten (GitHub-Build) werden sie als übersprungen gemeldet. Ebenso jeder Fall, der kein D3D9-Gerät
// bekommt (no_device.h), dafür braucht der Fall selbst nichts zu tun.
// Im Leck-Build (tools/check.ps1 -Only leak) läuft jeder Fall zweimal, er muss deshalb wiederholbar sein.
#include <string>
#include <vector>

#include "no_device.h"
#include "re/test.h"

#define NFSU_TEST_(register_as, name)                                      \
    static void name##_body(const std::string& game_dir);                  \
    register_as(name) {                                                    \
        ::nfsu::test::run_unless_no_device(#name, &name##_body, game_dir); \
    }                                                                      \
    static void name##_body([[maybe_unused]] const std::string& game_dir)

#define NFSU_TEST(name) NFSU_TEST_(RE_TEST, name)
#define NFSU_TEST_DATA(name) NFSU_TEST_(RE_TEST_DATA, name)

namespace nfsu::test {

using re::test::check;
using re::test::progress;

}  // namespace nfsu::test
