// Which sound a key makes on the open screen.
#include <optional>

#include "frontend/front_end_flow.h"
#include "frontend/screen_sounds.h"

namespace nfsu::frontend {

void FrontEndFlow::cue_key(UiSound key) {
    std::optional<UiSound> sound = key;
    if (dialog_) {
        // Windows sound like most screens.
    } else if (screen_ == Screen::Tuning || screen_ == Screen::UgShop) {
        // Our page of all parts and levels stands for two of the original. Its rows are the entries that Left and Right
        // step through there, and Accept sounds like opening one of them.
        const int path = screen_ == Screen::Tuning ? tuning_.path() : career_.shop().path();
        if (key == UiSound::Select)
            sound = performance_sound(path);
        else if (key == UiSound::Up || key == UiSound::Left)
            sound = UiSound::GarageLeft;
        else if (key == UiSound::Down || key == UiSound::Right)
            sound = UiSound::GarageRight;
    } else {
        const std::optional<UiSound> entry =
            screen_ == Screen::Garage && key == UiSound::Select ? garage_.accept_sound() : std::nullopt;
        sound = entry ? entry : screen_sound(key, player_->package().name);
    }
    if (sound) sounds_.push_back(*sound);
}

}  // namespace nfsu::frontend
