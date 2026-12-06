#pragma once
// Log aus common/ (re/log.h): schreibt in die Datei von log_open (nfsu.log neben der Exe) und in den
// Debugger-Ausgabestrom.
#include <string>

#include "re/log.h"

namespace nfsu {

using re::log_line;
using re::log_open;

}  // namespace nfsu
