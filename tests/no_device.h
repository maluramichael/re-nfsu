#pragma once
// Fälle ohne Direct3D-9-Gerät (re-playbook HANDBUCH.md Abschnitt 22). Die Makros in check.h führen jeden Fall durch
// run_unless_no_device; ein Fall, der an NoDeviceError scheitert, ist weder bestanden noch gescheitert, sondern
// übersprungen. anvils src/test_main.cpp kennt nur "übersprungen, weil Spieldaten fehlen", deshalb schreibt
// no_device.cpp die Namen nach dem Lauf in test-results.json von "cases" nach "skipped" um.
#include <string>
#include <vector>

#include "re/test.h"

namespace nfsu::test {

void run_unless_no_device(const char* name, re::test::TestFn body, const std::string& game_dir);

// test-results.json mit den Namen unter "skipped" statt "cases". Gescheiterte Fälle (false) bleiben stehen. Leer, wenn
// ein Name gar nicht unter "cases" steht (Format geändert).
std::string mark_skipped(std::string json, const std::vector<std::string>& names);

// True if a NUL-separated command line has a non-empty third argument (the test filter).
bool cmdline_has_filter_argument(const std::string& cmdline);

}  // namespace nfsu::test
