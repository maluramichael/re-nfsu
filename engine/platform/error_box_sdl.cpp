#include <SDL.h>

#include "platform/error_box.h"

namespace nfsu {

void show_error_box(const std::string& title, const std::string& text) {
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, title.c_str(), text.c_str(), nullptr);
}

}  // namespace nfsu
