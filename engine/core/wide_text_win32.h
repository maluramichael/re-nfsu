#pragma once
// Between the UTF-8 of the engine and the UTF-16 of the wide Windows functions.
#include <string>

namespace nfsu {

std::wstring wide_from_utf8(const std::string& text);
std::string utf8_from_wide(const std::wstring& text);

}  // namespace nfsu
