#include "frontend/context_help.h"

#include <algorithm>
#include <string>

#include "core/hash.h"
#include "frontend/feng_text.h"

namespace nfsu::frontend {
namespace {

uint32_t help_label(const std::string& object_name) {
    return string_hash("PCHELP_" + object_name);
}

}  // namespace

ContextHelp::ContextHelp(const FengPackage* package) {
    if (!package) return;
    package_ = std::make_unique<FengPackage>(*package);
    player_ = std::make_unique<PackagePlayer>(*package_);
    help_object_ = find_named(*player_, "CONTEXTHELP");
    if (help_object_ >= 0) player_->set_visible(help_object_, false);
}

void ContextHelp::hide() {
    if (player_ && help_object_ >= 0) player_->set_visible(help_object_, false);
    visible_ = false;
}

void ContextHelp::update(const MenuPointer& pointer, const std::vector<const PackagePlayer*>& pages,
                         const std::vector<Font>& fonts, const LanguageTable& language, double dt_seconds) {
    if (!player_ || help_object_ < 0) return;
    player_->update(static_cast<float>(dt_seconds * 1000.0));
    if (pointer.moved) {
        // 0x41e670 starts the second of rest again whenever the mouse moves (0x7064a4/0x7064a8).
        hover_page_ = nullptr;
        hover_object_ = -1;
        hover_seconds_ = 0;
        hide();
        return;
    }
    const MenuMouse mouse(pointer, &fonts, &language);
    const PackagePlayer* page = nullptr;
    int object = -1;
    if (pointer.inside) {
        for (const PackagePlayer* p : pages) {
            if (!p) continue;
            object = mouse.help_object(*p);
            if (object >= 0) {
                page = p;
                break;
            }
        }
    }
    if (!page) {
        hover_page_ = nullptr;
        hover_object_ = -1;
        hover_seconds_ = 0;
        hide();
        return;
    }
    const std::string& name = page->package().objects[size_t(object)].label_name;
    if (!language.find(help_label(name))) {
        hover_page_ = nullptr;
        hover_object_ = -1;
        hover_seconds_ = 0;
        hide();
        return;
    }
    if (page != hover_page_ || object != hover_object_) {
        hover_page_ = page;
        hover_object_ = object;
        hover_seconds_ = 0;
        hide();
    }
    hover_seconds_ += dt_seconds;
    if (hover_seconds_ < kHoverSeconds) {
        hide();
        return;
    }
    player_->set_label(help_object_, help_label(name));
    player_->set_visible(help_object_, true);
    place(pointer, fonts, language);
    visible_ = true;
}

void ContextHelp::place(const MenuPointer& pointer, const std::vector<Font>& fonts, const LanguageTable& language) {
    const ObjectState& state = player_->state(size_t(help_object_));
    const float px = state.data.f(data_offset::Position);
    const float py = state.data.f(data_offset::Position + 1);
    const MenuMouse measure({}, &fonts, &language);
    const std::optional<MenuRect> before = measure.rect(*player_, help_object_);
    if (!before) return;
    const float want_x = pointer.x + 10.0f;  // 0x6cca94
    const float want_y = pointer.y - 20.0f;  // 0x6ccb4c
    float x = px + want_x - before->x0;
    float y = py + want_y - before->y0;
    player_->set_position(help_object_, x, y);
    if (const std::optional<MenuRect> now = measure.rect(*player_, help_object_)) {
        float shift_x = 0, shift_y = 0;
        if (now->x1 > 320) shift_x = 320 - now->x1;
        if (now->x0 + shift_x < -320) shift_x = -320 - now->x0;
        if (now->y1 > 240) shift_y = 240 - now->y1;
        if (now->y0 + shift_y < -240) shift_y = -240 - now->y0;
        if (shift_x != 0 || shift_y != 0) player_->set_position(help_object_, x + shift_x, y + shift_y);
    }
}

}  // namespace nfsu::frontend
