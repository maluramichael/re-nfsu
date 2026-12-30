#include "frontend/options_screens.h"

#include <string>

#include "frontend/feng_text.h"
#include "render/backend.h"

namespace nfsu::frontend {

std::optional<std::u16string> OptionsScreens::take_question() {
    if (question_sent_ || (!pending_renderer_ && !pending_default_)) return std::nullopt;
    question_sent_ = true;
    if (pending_default_) return widen(std::string("Reset graphics settings to default?"));
    return widen(std::string("Changing the renderer to ") + render::backend_label(*pending_renderer_) +
                 " requires a restart of the game. Continue?");
}

void OptionsScreens::answer_question(bool yes) {
    if (pending_default_) {
        if (yes) {
            settings().graphics = GraphicsSettings{};
            changes_.save = true;
        }
    } else if (pending_renderer_ && yes) {
        settings().display.renderer = *pending_renderer_;
        changes_.save = true;
        changes_.display = true;  // Display::request writes the renderer to nfsu.ini; the device waits for a restart
    }
    pending_renderer_.reset();
    pending_default_ = false;
    question_sent_ = false;
}

}  // namespace nfsu::frontend
