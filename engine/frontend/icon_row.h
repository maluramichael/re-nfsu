#pragma once
// The row of pictures at the top of the race map, the track and car selection and the garage pages (FEListBox,
// Speed.exe 1.4, 0x4f8370 to 0x4f8b80). The "thumb" objects of the package carry the items, the selected one comes to
// rest at the place of "master_thumb". A new selection scrolls there, the selected picture pulses.
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace nfsu::frontend {

class PackagePlayer;

struct ThumbNames {
    const char* item = "thumb";
    const char* master = "master_thumb";
};

struct IconList {
    std::vector<uint32_t> textures;
    size_t selected = 0;
    std::vector<bool> still;  // items that do not pulse (flag of 0x4f8730), empty = all pulse
};

class IconRow {
public:
    // Starts at rest on the selected item.
    IconRow(PackagePlayer& page, const ThumbNames& names, IconList list);

    bool shows(const ThumbNames& names, const std::vector<uint32_t>& textures) const;
    void select(size_t item);
    void update(PackagePlayer& page, double dt_ms);

    size_t selected() const { return selected_; }
    bool at_rest() const { return time_ >= 1; }

private:
    float target() const;
    void place(PackagePlayer& page) const;

    std::string item_name_, master_name_;
    std::vector<uint32_t> textures_;
    std::vector<bool> still_;
    std::vector<int> objects_;
    float width_ = 0, height_ = 0, center_x_ = 0, center_y_ = 0;
    size_t selected_ = 0;
    // Scroll position (0x593ec0): a cubic from start_ with start_speed_ to the target with speed 0, time_ from 0 to 1.
    float offset_ = 0, speed_ = 0;
    float start_ = 0, start_speed_ = 0;
    double time_ = 1, pulse_ = 0;
};

// Shows these pictures on the page. The first call and a new list jump to the selected item, otherwise the row scrolls.
void show_thumbs(PackagePlayer& page, const ThumbNames& names, const IconList& list);
// All items pulse. icons: names of the textures.
void show_event_thumbs(PackagePlayer& page, const std::vector<std::string>& icons, size_t selected,
                       const ThumbNames& names = {});

}  // namespace nfsu::frontend
