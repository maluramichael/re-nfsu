// USER PROFILE in the flow of the menus: its keys and what follows from them.
#include "frontend/feng_text.h"
#include "frontend/front_end_flow.h"

namespace nfsu::frontend {
namespace {

constexpr uint32_t kContinueLabel = 0xde02cf84;   // "CONTINUE"
constexpr uint32_t kDeleteQuestion = 0x2c8ec31d;  // "Are you sure you want to delete^the profile named %s?"

}  // namespace

void FrontEndFlow::set_profiles(Profiles* profiles) {
    profiles_.set_data(profiles, career_.career());
    load_save_.set_data(profiles, career_.career());
    if (profiles_.enabled() && !profiles_.has_profile()) show(Screen::Profile);
}

// Answer of the profile page: show the message, or go to the main menu with the new profile.
void FrontEndFlow::profile_result(const ProfileScreens::Outcome& outcome) {
    if (outcome.message) open_notice(outcome.message, kContinueLabel);
    if (!outcome.chosen) return;
    reset_career_state();
    if (const GameOptions* o = profiles_.options()) options_.set_options(*o);
    show(Screen::MainMenu);
}

void FrontEndFlow::press_profile(MenuKey key) {
    switch (key) {
        case MenuKey::Up:
        case MenuKey::Down:
            profiles_.move(key == MenuKey::Up ? -1 : 1, *player_);
            break;
        case MenuKey::Left:
        case MenuKey::Right:
            profiles_.cursor(key == MenuKey::Left ? -1 : 1, *player_);
            break;
        case MenuKey::Accept:
            profile_result(profiles_.accept(*player_));
            break;
        case MenuKey::Back:
            // The page has no way back (0x4183b0); while typing it is the backspace key.
            if (profiles_.typing()) type_char('\b');
            break;
        case MenuKey::Delete: {
            question_profile_ = profiles_.selected();
            if (question_profile_.empty()) break;
            std::u16string text = text_of(kDeleteQuestion);
            const size_t at = text.find(u"%s");
            if (at != std::u16string::npos) text.replace(at, 2, widen(question_profile_));
            open_question(Question::DeleteProfile, text);
            break;
        }
        case MenuKey::Quit:
        case MenuKey::Customize:
        case MenuKey::Tutorial:
            break;
    }
}

}  // namespace nfsu::frontend
