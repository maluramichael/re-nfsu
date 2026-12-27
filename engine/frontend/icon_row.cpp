#include "frontend/icon_row.h"

#include <algorithm>
#include <cmath>

#include "frontend/feng_hash.h"
#include "frontend/feng_player.h"
#include "frontend/feng_text.h"

namespace nfsu::frontend {
namespace {
// Abstand von der Mitte, bis zu dem ein Eintrag zu sehen ist (0x6ccd18, 0x6ccb70), und bei dem er auf null
// geschrumpft wäre (0x6cc910, 0x6cc914 = 1/320).
constexpr float kThumbWindow = 200.0f;
constexpr float kThumbVanish = 320.0f;
constexpr double kScrollSeconds = 0.5;  // 0x4f8370
constexpr float kPulseWindow = 3.0f;    // only this close to the middle (0x6ccdc8, 0x6cc7ac)
// The original adds 0.03 per frame (0x6ccc58). Taken as 60 frames per second, which is an assumption.
constexpr double kPulsePerSecond = 0.03 * 60;
}  // namespace

IconRow::IconRow(PackagePlayer& page, const ThumbNames& names, IconList list)
    : item_name_(names.item),
      master_name_(names.master),
      textures_(std::move(list.textures)),
      still_(std::move(list.still)),
      selected_(list.selected) {
    const uint32_t item = feng_hash(item_name_);
    for (size_t i = 0; i < page.object_count(); ++i)
        if (page.package().objects[i].hash == item) objects_.push_back(int(i));
    if (const int master = find_named(page, master_name_); master >= 0) {
        const ObjectData& m = page.state(size_t(master)).data;
        width_ = m.f(data_offset::Size), height_ = m.f(data_offset::Size + 1);
        center_x_ = m.f(data_offset::Position), center_y_ = m.f(data_offset::Position + 1);
        hide_prefixed(page, master_name_);
    }
    offset_ = target();
    place(page);
}

bool IconRow::shows(const ThumbNames& names, const std::vector<uint32_t>& textures) const {
    return item_name_ == names.item && master_name_ == names.master && textures_ == textures;
}

float IconRow::target() const {
    return -float(selected_) * width_;
}

void IconRow::select(size_t item) {
    if (item == selected_) return;
    selected_ = item;
    // From where the row is now and as fast as it moves now, so a key pressed on the way does not jerk (0x4f8910).
    start_ = offset_;
    start_speed_ = speed_;
    time_ = 0;
}

void IconRow::update(PackagePlayer& page, double dt_ms) {
    const double seconds = dt_ms / 1000;
    if (!at_rest()) {
        time_ += seconds / kScrollSeconds;
        if (at_rest()) {
            offset_ = target();
            speed_ = 0;
        } else {
            const float way = target() - start_;
            const float a = start_speed_ - 2 * way, b = 3 * way - 2 * start_speed_, t = float(time_);
            offset_ = ((a * t + b) * t + start_speed_) * t + start_;
            speed_ = (3 * a * t + 2 * b) * t + start_speed_;
        }
    }
    place(page);
    // Pulse (0x4f89d0): alpha from half to full, size from 98.5 % to 100 %, one way up and one down.
    if (selected_ >= textures_.size() || objects_.empty() || std::fabs(offset_ - target()) >= kPulseWindow) return;
    if (selected_ >= still_.size() || !still_[selected_]) {
        const float wave = float(pulse_ <= 1 ? pulse_ : 2 - pulse_);
        const float alpha = std::min(255.0f, wave * 255.0f * 1.1f + 127.5f);
        const float size = alpha * 0.000117647f + 0.97f;
        page.place(objects_[selected_ % objects_.size()], center_x_ + offset_ - target(), center_y_, width_ * size,
                   height_ * size, int(alpha));
    }
    pulse_ += seconds * kPulsePerSecond;
    if (pulse_ > 2) pulse_ = 0;
}

void IconRow::place(PackagePlayer& page) const {
    if (objects_.empty()) return;
    std::vector<bool> in_sight(objects_.size());
    for (size_t item = 0; item < textures_.size(); ++item) {
        // 0x4f8b80: Mitte im Abstand der Breite, Größe 1 - |x| / 320, Unterkante bleibt, Alpha mit der dritten Potenz.
        const float x = center_x_ + float(item) * width_ + offset_;
        if (std::fabs(x) > kThumbWindow) continue;
        const float s = 1.0f - std::fabs(x) / kThumbVanish;
        // A list may be longer than the row of objects: only a few items are in sight at a time.
        const int o = objects_[item % objects_.size()];
        in_sight[item % objects_.size()] = true;
        page.place(o, x, center_y_ + height_ * (1 - s) * 0.5f, width_ * s, height_ * s, int(255.0f * s * s * s));
        page.set_texture(o, textures_[item]);
    }
    for (size_t i = 0; i < objects_.size(); ++i) page.set_visible(objects_[i], in_sight[i]);
}

void show_thumbs(PackagePlayer& page, const ThumbNames& names, const IconList& list) {
    std::optional<IconRow>& row = page.icon_row();
    if (row && row->shows(names, list.textures))
        row->select(list.selected);
    else if (find_named(page, names.master) >= 0)
        row.emplace(page, names, list);
}

void show_event_thumbs(PackagePlayer& page, const std::vector<std::string>& icons, size_t selected,
                       const ThumbNames& names) {
    IconList list;
    list.selected = selected;
    list.textures.reserve(icons.size());
    for (const std::string& icon : icons) list.textures.push_back(feng_hash(icon));
    show_thumbs(page, names, list);
}

}  // namespace nfsu::frontend
