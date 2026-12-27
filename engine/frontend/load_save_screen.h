#pragma once
// Save games of a profile on the original package PC_LoadSave.fng (Speed.exe 1.4: constructor 0x416d10, messages
// 0x417290): eight rows with name and date. OPTIONS, SAVE/LOAD opens it for saving or loading, SAVE in the
// Underground menu for saving. Fills the package from game/profiles.h and answers the keys; which package runs and the
// windows with questions belong to FrontEndFlow. No graphics. docs/frontend/spielerprofile.md, section "Save games".
#include <cstdint>
#include <optional>
#include <string>

#include "frontend/feng_player.h"
#include "frontend/menu_key.h"
#include "frontend/menu_mouse.h"
#include "frontend/screen.h"
#include "frontend/text_entry.h"

namespace nfsu {
class Career;
class Profiles;
}  // namespace nfsu

namespace nfsu::frontend {

class LoadSaveScreen {
public:
    // A question the page needs answered before it goes on.
    enum class Ask { None, Overwrite, Load, SaveFailed, LoadFailed };
    struct Outcome {
        Ask ask = Ask::None;
        bool loaded = false;  // career is another one now
    };

    void set_data(Profiles* profiles, Career* career) {
        profiles_ = profiles;
        career_ = career;
    }
    // Before the page is shown. from: where Back leads to.
    void open(bool saving, Screen from);
    bool saving() const { return saving_; }
    Screen from() const { return from_; }
    int selected() const { return slot_; }

    void setup(PackagePlayer& page);
    void move(int dy, PackagePlayer& page);
    // Mouse: the row under the pointer is chosen, a click is Accept. Not while a name is typed.
    std::optional<MenuKey> point(const MenuMouse& mouse, PackagePlayer& page);
    void cursor(int dx, PackagePlayer& page);
    Outcome accept(PackagePlayer& page);
    Outcome type(char c, PackagePlayer& page);
    Outcome answer(bool yes, PackagePlayer& page);
    void update(double dt_ms, PackagePlayer& page);
    bool typing() const { return entry_.active(); }

    // Text and first button of the window (language labels).
    static uint32_t question_text(Ask what);
    static uint32_t yes_label(Ask what);

private:
    Outcome ask(Ask what) {
        asked_ = what;
        return {what, false};
    }
    void show_row(PackagePlayer& page, int slot) const;
    void show_entry(PackagePlayer& page) const;
    void start_entry(PackagePlayer& page);
    void focus(PackagePlayer& page, int slot);
    Outcome load(PackagePlayer& page);

    Profiles* profiles_ = nullptr;
    Career* career_ = nullptr;
    TextEntry entry_;
    Ask asked_ = Ask::None;
    Screen from_ = Screen::OptionsList;
    bool saving_ = true;
    int slot_ = 0;
};

}  // namespace nfsu::frontend
