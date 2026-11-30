#pragma once
#include <string>

namespace nfsu {

// Schreibt nach nfsu.log neben der Exe und in den Debugger-Ausgabestrom.
void log_open(const std::string& path);
void log_line(const char* fmt, ...);

}  // namespace nfsu
