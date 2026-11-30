#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace nfsu {

// Liest eine ganze Datei. Wirft std::runtime_error mit Pfad, wenn das nicht geht.
std::vector<uint8_t> read_file(const std::string& path);

bool file_exists(const std::string& path);

// Verbindet zwei Pfadteile mit genau einem Backslash.
std::string path_join(const std::string& a, const std::string& b);

// Verzeichnis der laufenden Exe (ohne abschließenden Backslash).
std::string exe_directory();

}  // namespace nfsu
