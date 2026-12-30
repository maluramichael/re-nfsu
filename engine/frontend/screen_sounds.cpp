#include "frontend/screen_sounds.h"

#include <stdexcept>

namespace nfsu::frontend {
namespace {

// The list at 0x746c90, as far as our menus open these packages. The two pages of the garage that are missing there
// sound like the other menus.
bool sounds_like_garage(std::string_view package) {
    if (package == "MU_GaragePresets.fng" || package == "MU_GarageVinylPrompt.fng") return false;
    return package.substr(0, 9) == "MU_Garage" || package == "MU_QuickRaceCarSelect.fng" ||
           package == "MU_MainMenuCarCustomize.fng";
}

std::optional<UiSound> garage_sound(UiSound key) {  // 0x4cce70
    switch (key) {
        case UiSound::Up:
        case UiSound::Down:
            return std::nullopt;
        case UiSound::Left:
            return UiSound::GarageLeft;
        case UiSound::Right:
            return UiSound::GarageRight;
        default:
            return key;
    }
}

std::optional<UiSound> career_car_sound(UiSound key) {  // 0x4cce10
    switch (key) {
        case UiSound::Up:
        case UiSound::Down:
            return std::nullopt;
        case UiSound::Left:
            return UiSound::CareerCarLeft;
        case UiSound::Right:
            return UiSound::CareerCarRight;
        case UiSound::Select:
            return UiSound::Choose;
        default:
            return key;
    }
}

std::optional<UiSound> trax_sound(UiSound key) {  // row of the table at 0x746c04
    switch (key) {
        case UiSound::Left:
        case UiSound::Right:
            return std::nullopt;  // the original asks for 0x4c, which has no sample in the bank
        case UiSound::Select:
            return UiSound::TraxSelect;
        default:
            return key;
    }
}

}  // namespace

std::optional<UiSound> screen_sound(UiSound key, std::string_view package) {
    if (package == "MU_UG_ChooseCareerCar.fng") return career_car_sound(key);
    if (package == "EA_TRAX_Jukebox.fng") return trax_sound(key);
    return sounds_like_garage(package) ? garage_sound(key) : key;
}

UiSound performance_sound(int path) {
    if (path < 0 || path >= kPerformanceSounds) throw std::out_of_range("performance part without a menu sound");
    return static_cast<UiSound>(static_cast<int>(UiSound::Weight) + path);
}

}  // namespace nfsu::frontend
