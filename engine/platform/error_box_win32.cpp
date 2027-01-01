#include "platform/error_box.h"

#include "core/wide_text_win32.h"
#include "platform/os.h"

namespace nfsu {

void show_error_box(const std::string& title, const std::string& text) {
    MessageBoxW(nullptr, wide_from_utf8(text).c_str(), wide_from_utf8(title).c_str(), MB_ICONERROR | MB_OK);
}

}  // namespace nfsu
