#include "platform/error_box.h"

#include "platform/os.h"

namespace nfsu {

void show_error_box(const std::string& title, const std::string& text) {
    MessageBoxA(nullptr, text.c_str(), title.c_str(), MB_ICONERROR | MB_OK);
}

}  // namespace nfsu
