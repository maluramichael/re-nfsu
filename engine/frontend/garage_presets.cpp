// Store and Restore Custom Car: the two entries BROWSER_PRESETS of CUSTOMIZE RIDE and their page MU_GaragePresets.fng
// (Speed.exe 1.4, page 0x4e7a40 to 0x4e8020). Ten slots, the car of a used one turns in the garage, an empty one shows
// none. Details: docs/module-garage.md, "Store and Restore Custom Car".
#include "core/log.h"
#include "frontend/car_names.h"
#include "frontend/feng_text.h"
#include "frontend/garage_screens.h"
#include "frontend/icon_row.h"

namespace nfsu::frontend {
namespace {

constexpr uint32_t kRestoreTitle = 0xd730ca44;     // "Restore Custom Car", entry and title
constexpr uint32_t kStoreTitle = 0xac20c713;       // "Store Custom Car"
constexpr uint32_t kEmpty = 0x02b70ace;            // "Empty", 0x4e7cbc
constexpr uint32_t kReplaceQuestion = 0x56f12f8f;  // "Do you really want to replace this custom car?", 0x4e7e86
constexpr uint32_t kRestoreQuestion = 0x86d59539;  // "Restoring this custom car will replace ...", 0x4e7e21

}  // namespace

// Outside the career the hub has Restore, then Store Custom Car, both on the same package (0x504e02); which one was
// chosen is the mode of the page (0x505224).
void GarageScreens::add_preset_entries(std::vector<Entry>& hub) {
    for (const bool store : {false, true}) {
        Entry e{store ? kStoreTitle : kRestoreTitle, {}, "BROWSER_PRESETS", Page{}};
        e.next.kind = Kind::Presets;
        e.next.store = store;
        hub.push_back(e);
    }
}

const CustomCarPreset* GarageScreens::preset() const {
    if (kind() != Kind::Presets || !career_) return nullptr;
    const std::optional<CustomCarPreset>& slot = career_->garage().presets.at(pages_.back().index);
    return slot ? &*slot : nullptr;
}

// The cursor starts on Cancel (0x4e7e00).
void GarageScreens::ask_on_cancel(Ask what, uint32_t message) {
    Dialog question{message, true};
    question.on_cancel = true;
    ask(what, question);
}

// Store: an empty slot takes the car at once, a used one asks first. Restore: a used slot asks, an empty one does
// nothing (0x4e7e00).
GarageScreens::Result GarageScreens::accept_preset() {
    const bool used = preset() != nullptr;
    if (pages_.back().store) {
        if (used)
            ask_on_cancel(Ask::StorePreset, kReplaceQuestion);
        else
            store_preset();
    } else if (used) {
        ask_on_cancel(Ask::RestorePreset, kRestoreQuestion);
    }
    return Result::Stay;
}

void GarageScreens::store_preset() {
    const std::string& stored = shop_->car().name;
    career_->garage().store_preset(pages_.back().index, stored);
    changed();
    log_line("Garage: %s stored in slot %zu", stored.c_str(), pages_.back().index + 1);
}

// The garage goes on with the car of the slot: it is the one the car selection shows afterwards (0x4abe90).
GarageScreens::Result GarageScreens::restore_preset() {
    const std::optional<std::string> slot_car = career_->garage().restore_preset(pages_.back().index);
    if (!slot_car) return Result::Stay;
    const std::string& restored = *slot_car;
    if (restored != shop_->car().name) {
        std::unique_ptr<PartsShop> shop = make_shop(*career_, restored, shop_->career_mode());
        if (!shop) {
            log_line("Garage: no car '%s' for slot %zu", restored.c_str(), pages_.back().index + 1);
            return Result::Stay;
        }
        shop_ = std::move(shop);
    }
    changed();
    log_line("Garage: %s restored from slot %zu", restored.c_str(), pages_.back().index + 1);
    return Result::Restored;
}

// The row of ten pictures, the title by the entry chosen, under it the name of the car or "Empty" (0x4e7c80).
void GarageScreens::show_presets(PackagePlayer& page, const LanguageTable& language) const {
    const Page& p = pages_.back();
    show_event_thumbs(page, std::vector<std::string>(kPresetSlots, "GENERIC_STOCK"), p.index,
                      ThumbNames{"car_thumb", "master_thumb"});
    set_named_text(page, "ModeTitle",
                   p.store ? language_text(language, kStoreTitle, u"Store Custom Car")
                           : language_text(language, kRestoreTitle, u"Restore Custom Car"));
    std::u16string name = language_text(language, kEmpty, u"Empty");
    if (const CustomCarPreset* slot = preset())
        name = language_text(language, car_model_name_hash(slot->car), widen(slot->car).c_str());
    set_named_text(page, "Presets", name);
    hide_prefixed(page, "LockedIcon");  // 0x4e7bba
}

}  // namespace nfsu::frontend
