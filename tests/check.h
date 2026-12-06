#pragma once
// Testrahmen aus common/ (re/test.h, re-playbook HANDBUCH.md Abschnitte 13 und 27) unter den Namen des Projekts:
// Jede tests/test_*.cpp registriert Fälle mit NFSU_TEST(name) { ... } und prüft mit check(bedingung, text).
// Fälle bekommen das Spielverzeichnis als game_dir. Fälle, die Spieldaten brauchen, heißen NFSU_TEST_DATA(name):
// ohne Spieldaten (GitHub-Build) werden sie als übersprungen gemeldet.
// Im Leck-Build (tools/check.ps1 -Only leak) läuft jeder Fall zweimal, er muss deshalb wiederholbar sein.
#include <string>
#include <vector>

#include "re/test.h"

#define NFSU_TEST(name) RE_TEST(name)
#define NFSU_TEST_DATA(name) RE_TEST_DATA(name)

namespace nfsu::test {

using re::test::check;
using re::test::progress;

}  // namespace nfsu::test
