#include "frontend/load_save_screen.h"

#include <algorithm>
#include <optional>

#include "frontend/feng_text.h"
#include "game/career.h"
#include "game/profiles.h"

namespace nfsu::frontend {
namespace {

constexpr uint32_t kSaveTitle = 0x40e8a107;  // "Save Game" (0x416bb0)
constexpr uint32_t kLoadTitle = 0xaa3f09d8;  // "Load Game"
constexpr uint32_t kOk = 0x639;
constexpr uint32_t kRetry = 0x039df715;
constexpr const char* kEmptySlot = "------------";  // name and date of a free row (0x416fc0)

std::string numbered(const char* name, int slot) {
    return std::string(name) + "_0" + std::to_string(slot + 1);
}

}  // namespace

uint32_t LoadSaveScreen::question_text(Ask what) {
    switch (what) {
        case Ask::Overwrite:
            return 0x4e20c880;  // "Overwrite Existing Save Game?" (0x417210)
        case Ask::Load:
            return 0xd36620fe;  // "Any unsaved changes to the current profile will be lost ..." (0x4171a0)
        case Ask::SaveFailed:
            return 0xa959b6be;  // "Save Failed" (0x4170a0)
        case Ask::LoadFailed:
            return 0xc1ed97cf;  // "Load Failed" (0x417100)
        case Ask::None:
            break;
    }
    return 0;
}

uint32_t LoadSaveScreen::yes_label(Ask what) {
    return what == Ask::SaveFailed || what == Ask::LoadFailed ? kRetry : kOk;
}

void LoadSaveScreen::open(bool saving, Screen from) {
    saving_ = saving;
    from_ = from;
    slot_ = 0;
    asked_ = Ask::None;
    entry_.stop();
}

void LoadSaveScreen::setup(PackagePlayer& page) {
    entry_.stop();
    // The package fades its parts in with events sent to all objects (script "CALL" of its first object), which
    // PackagePlayer does not deliver: start "APPEAR" here, as for the controls page of the options.
    for (size_t i = 0; i < page.object_count(); ++i) page.run_script(int(i), feng_hash("APPEAR"));
    const int title = find_named(page, "title");
    if (title >= 0) page.set_label(title, saving_ ? kSaveTitle : kLoadTitle);
    for (int i = 0; i < kSaveSlots; ++i) show_row(page, i);
    focus(page, slot_);
}

void LoadSaveScreen::show_row(PackagePlayer& page, int slot) const {
    const std::optional<SaveSlot> s = profiles_ ? profiles_->slot(slot) : std::nullopt;
    set_named_text(page, numbered("GameID", slot), s ? s->name : std::string(kEmptySlot));
    set_named_text(page, numbered("GameDate", slot), s ? s->date : std::string(kEmptySlot));
}

// The buttons Save_0N hand Highlight and Unhighlight on to the texts and the bar of their row.
void LoadSaveScreen::focus(PackagePlayer& page, int slot) {
    if (slot != slot_) forward_message(page, find_named(page, numbered("Save", slot_)), message::Unhighlight);
    slot_ = slot;
    const int button = find_named(page, numbered("Save", slot));
    page.set_focus(button);
    forward_message(page, button, message::Highlight);
}

void LoadSaveScreen::move(int dy, PackagePlayer& page) {
    if (entry_.active() || dy == 0) return;
    focus(page, std::clamp(slot_ + dy, 0, kSaveSlots - 1));
}

std::optional<MenuKey> LoadSaveScreen::point(const MenuMouse& mouse, PackagePlayer& page) {
    if (entry_.active()) return std::nullopt;
    for (int i = 0; i < kSaveSlots; ++i) {
        if (!mouse.over(page, numbered("Save", i))) continue;
        if (i != slot_) focus(page, i);
        return mouse.clicked() ? std::optional(MenuKey::Accept) : std::nullopt;
    }
    return std::nullopt;
}

void LoadSaveScreen::show_entry(PackagePlayer& page) const {
    set_named_text(page, numbered("GameID", slot_), entry_.shown());
}

void LoadSaveScreen::start_entry(PackagePlayer& page) {
    entry_.start(kSaveNameLength);
    show_entry(page);
}

void LoadSaveScreen::cursor(int dx, PackagePlayer& page) {
    if (!entry_.active() || dx == 0) return;
    entry_.move(dx);
    show_entry(page);
}

LoadSaveScreen::Outcome LoadSaveScreen::accept(PackagePlayer& page) {
    if (!profiles_ || !career_) return {};
    if (entry_.active()) return type('\r', page);
    // A file that is there counts as used, also a damaged one: it is not overwritten without asking (0x41d0d0).
    const bool used = profiles_->slot_used(slot_);
    if (!saving_) return used ? ask(Ask::Load) : Outcome{};
    if (used) return ask(Ask::Overwrite);
    start_entry(page);
    return {};
}

LoadSaveScreen::Outcome LoadSaveScreen::type(char c, PackagePlayer& page) {
    if (!profiles_ || !career_) return {};
    switch (entry_.put(c)) {
        case TextEntry::Event::Changed:
            show_entry(page);
            break;
        case TextEntry::Event::Cancelled:
            show_row(page, slot_);
            break;
        case TextEntry::Event::Accepted: {  // 0x417060: the save game, then the running state of the profile
            const bool ok = profiles_->write_slot(slot_, entry_.text(), *career_);
            show_row(page, slot_);
            if (!ok) return ask(Ask::SaveFailed);
            profiles_->save(*career_);
            break;
        }
        case TextEntry::Event::None:
            break;
    }
    return {};
}

// 0x417160: the career of the save game becomes the running state of the profile.
LoadSaveScreen::Outcome LoadSaveScreen::load(PackagePlayer& page) {
    const bool ok = profiles_->read_slot(slot_, *career_);
    show_row(page, slot_);
    if (!ok) return ask(Ask::LoadFailed);
    profiles_->save(*career_);
    return {Ask::None, true};
}

LoadSaveScreen::Outcome LoadSaveScreen::answer(bool yes, PackagePlayer& page) {
    const Ask what = asked_;
    asked_ = Ask::None;
    if (!yes || what == Ask::None) return {};
    if (what == Ask::Load || what == Ask::LoadFailed) return load(page);
    start_entry(page);  // also after "Save Failed": Retry asks for the name again (0x7e9d91db)
    return {};
}

void LoadSaveScreen::update(double dt_ms, PackagePlayer& page) {
    if (!entry_.active()) return;
    entry_.update(float(dt_ms));
    show_entry(page);
}

}  // namespace nfsu::frontend
