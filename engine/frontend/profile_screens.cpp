#include "frontend/profile_screens.h"

#include <algorithm>

#include "frontend/feng_text.h"
#include "game/profiles.h"

// Verhalten nach Screen_MU_UG_NewOrLoad_PC2 (Konstruktor 0x417700, Nachrichten 0x4183b0, Liste 0x417e70, 0x418230,
// 0x4f9060). Die Nachrichtenfunktion steht nicht im Ghidra-Export bei Caliko06 (nur per Zeiger erreicht), sie ist am
// Speicherabbild gelesen.
namespace nfsu::frontend {
namespace {

constexpr int kRows = 5;                       // Player_DATA_01..05 und menubar1..5
constexpr uint32_t kNewLabel = 0x97a7ed57;     // "NEW DRIVER PROFILE"
constexpr uint32_t kNewHint = 0xa28e8717;      // "Enter new profile here"
constexpr uint32_t kLoadHint = 0x6b97052d;     // "Load your existing profile"
constexpr uint32_t kTooMany = 0x797e05e6;      // "Maximum number of profiles reached"
constexpr uint32_t kExists = 0xe4be358d;       // "Profile already exists, please enter a new profile."
constexpr uint32_t kSaveFailed = 0xa959b6be;   // "Save Failed"
constexpr uint32_t kDeleteError = 0xd58384eb;  // "An error occured whilst deleting profile!"

std::string row_name(int row) {
    return "Player_DATA_0" + std::to_string(row);
}
std::string bar_name(int row) {
    return "menubar" + std::to_string(row);
}

}  // namespace

bool ProfileScreens::has_profile() const {
    return enabled() && !profiles_->current().empty();
}

std::string ProfileScreens::current_name() const {
    return enabled() ? profiles_->current() : std::string();
}

const GameOptions* ProfileScreens::options() const {
    return has_profile() ? &profiles_->options() : nullptr;
}

void ProfileScreens::setup(PackagePlayer& page, bool prefer_new) {
    entry_.stop();
    index_ = top_ = 0;
    highlighted_ = 0;
    show_named(page, "help", false);
    show(page);
    select(page, prefer_new || !profiles_ || profiles_->names().empty());
}

void ProfileScreens::show(PackagePlayer& page) {
    const int count = profiles_ ? int(profiles_->names().size()) : 0;
    for (int row = 1; row <= kRows; ++row) {
        const int i = int(top_) + row - 1;
        const bool used = i < count;
        set_named_text(page, row_name(row), used ? profiles_->names()[size_t(i)] : std::string());
        show_named(page, row_name(row), used);
        show_named(page, bar_name(row), used);
    }
}

// Markierung: der Knopf (NewProfile oder menubarN) bekommt den Fokus, die Zeile ihr Skript "Highlight"
// (FireHighlight 0x4f8dd0) und die Beschreibung wird eingeblendet.
void ProfileScreens::select(PackagePlayer& page, bool on_new) {
    on_new_ = on_new;
    const int row = on_new ? 0 : int(index_ - top_) + 1;
    if (highlighted_ && highlighted_ != row)
        page.run_script(find_named(page, row_name(highlighted_)), script::Unhighlight);
    if (row && highlighted_ != row) page.run_script(find_named(page, row_name(row)), script::Highlight);
    highlighted_ = row;
    page.set_focus(find_named(page, on_new ? std::string("NewProfile") : bar_name(row)));
    const int text = find_named(page, "Description");
    page.set_label(text, on_new ? kNewHint : kLoadHint);
    page.run_script(text, feng_hash("FadeIn"));
}

void ProfileScreens::move(int dy, PackagePlayer& page) {
    if (!profiles_ || entry_.active() || dy == 0) return;
    const size_t count = profiles_->names().size();
    if (on_new_) {
        if (dy > 0 && count > 0) select(page, false);
        return;
    }
    if (dy > 0) {
        if (index_ + 1 >= count) return;
        ++index_;
        if (index_ >= top_ + kRows) ++top_;
    } else {
        if (index_ == 0) {  // über dem ersten Profil liegt NEW DRIVER PROFILE (0x418674..0x418695)
            select(page, true);
            return;
        }
        --index_;
        top_ = std::min(top_, index_);
    }
    show(page);
    select(page, false);
}

std::optional<MenuKey> ProfileScreens::point(const MenuMouse& mouse, PackagePlayer& page) {
    if (!profiles_ || entry_.active()) return std::nullopt;
    const std::optional<MenuKey> click = mouse.clicked() ? std::optional(MenuKey::Accept) : std::nullopt;
    const bool on_new = mouse.over(page, "NewProfile");
    size_t index = index_;
    bool hit = on_new;
    for (int row = 1; row <= kRows && !hit; ++row) {
        index = top_ + size_t(row) - 1;
        hit = index < profiles_->names().size() && mouse.over(page, bar_name(row));
    }
    if (!hit) return mouse.clicked() ? mouse.arrow(page) : std::nullopt;
    if (on_new != on_new_ || index != index_) {
        index_ = index;
        select(page, on_new);
    }
    return click;
}

void ProfileScreens::show_entry(PackagePlayer& page) {
    set_named_text(page, "NewProfile", entry_.shown());
}

void ProfileScreens::cursor(int dx, PackagePlayer& page) {
    if (!entry_.active() || dx == 0) return;
    entry_.move(dx);
    show_entry(page);
}

bool ProfileScreens::contains(const std::string& name) const {
    return profiles_ && profiles_->contains(name);
}

std::string ProfileScreens::selected() const {
    if (!profiles_ || on_new_ || entry_.active() || index_ >= profiles_->names().size()) return {};
    return profiles_->names()[index_];
}

ProfileScreens::Outcome ProfileScreens::accept(PackagePlayer& page) {
    if (!enabled()) return {};
    if (entry_.active()) return type('\r', page);
    if (on_new_) {
        entry_.start(kProfileNameLength);
        show_entry(page);
        return {};
    }
    const std::string name = selected();
    if (name.empty()) return {};
    if (!profiles_->current().empty()) profiles_->save(*career_);  // Profile::Load 0x41d030 sichert zuerst
    return {profiles_->select(name, *career_), 0};
}

ProfileScreens::Outcome ProfileScreens::type(char c, PackagePlayer& page) {
    if (!enabled()) return {};
    switch (entry_.put(c)) {
        case TextEntry::Event::Changed:
            show_entry(page);
            break;
        case TextEntry::Event::Accepted:
            return finish(page);
        case TextEntry::Event::Cancelled:
            page.set_label(find_named(page, "NewProfile"), kNewLabel);
            break;
        case TextEntry::Event::None:
            break;
    }
    return {};
}

// Nachricht 0xd03dd189 (0x4187a4..0x418835).
ProfileScreens::Outcome ProfileScreens::finish(PackagePlayer& page) {
    page.set_label(find_named(page, "NewProfile"), kNewLabel);
    if (!profiles_->current().empty()) profiles_->save(*career_);  // Profile::CreateNew 0x41cf40 sichert zuerst
    switch (profiles_->create(entry_.text(), *career_)) {
        case ProfileCreated::Ok:
            return {true, 0};
        case ProfileCreated::Full:
            return {false, kTooMany};
        case ProfileCreated::Exists:
            return {false, kExists};
        case ProfileCreated::Invalid:  // kann die Eingabe nicht liefern
        case ProfileCreated::Failed:
            break;
    }
    return {false, kSaveFailed};
}

void ProfileScreens::update(float dt_ms, PackagePlayer& page) {
    if (!entry_.active()) return;
    entry_.update(dt_ms);
    show_entry(page);
}

ProfileScreens::Outcome ProfileScreens::remove(const std::string& name, PackagePlayer& page) {
    if (!enabled()) return {};
    const bool ok = profiles_->remove(name);
    // Liste neu wie 0x35f8620b / 0x418902: erstes Profil, sonst NEW DRIVER PROFILE.
    index_ = top_ = 0;
    show(page);
    select(page, profiles_->names().empty());
    return {false, ok ? 0 : kDeleteError};
}

}  // namespace nfsu::frontend
