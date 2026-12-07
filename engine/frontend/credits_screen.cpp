#include "frontend/credits_screen.h"

#include <cstdio>

#include "frontend/feng_text.h"

namespace nfsu::frontend {
namespace {

// Zeilen 766..781 lässt das Spiel aus (0x4d6f40).
constexpr int kSkipFirst = 0x2fe, kSkipLast = 0x30d, kLines = 1000;
// Zeilenabstände (eigene Werte; das Spiel misst die Höhe des gesetzten Textes).
constexpr float kLine = 20.0f, kSmallHeader = 26.0f, kBigHeader = 32.0f;

bool strip(std::u16string& text, const char* tag) {
    const std::u16string t = widen(tag);
    if (text.compare(0, t.size(), t) != 0) return false;
    text.erase(0, t.size());
    return true;
}

}  // namespace

void CreditsScreen::setup(PackagePlayer& page, const LanguageTable& language) {
    lines_.clear();
    fields_.clear();
    scrolled_ = 0;
    total_ = 0;
    for (int i = 0; i < kLines; ++i) {
        if (i >= kSkipFirst && i <= kSkipLast) continue;
        char name[32];
        std::snprintf(name, sizeof(name), "CREDITS_LINE_%05d", i);
        const std::u16string* found = language.find(string_hash(name));
        if (!found) continue;
        Line line;
        line.text = *found;
        line.y = total_;
        float height = kLine;
        if (strip(line.text, "$HEADERBIG$"))
            line.header = true, height = kBigHeader;
        else if (strip(line.text, "$HEADERSMALL$"))
            line.header = true, height = kSmallHeader;
        // Im Textfeld beendet ein einzelnes "$" die Ausgabe.
        for (size_t at = line.text.find(u'$'); at != std::u16string::npos; at = line.text.find(u'$', at + 2))
            line.text.insert(at, 1, u'$');
        total_ += height;
        lines_.push_back(std::move(line));
    }
    const std::vector<FengObject>& objects = page.package().objects;
    uint32_t wanted = feng_hash("NameLine");  // ohne const: sonst meldet v141 den Überlauf der Hashrechnung
    for (size_t i = 0; i < objects.size(); ++i) {
        if (objects[i].hash != wanted) continue;
        const ObjectData& d = page.state(i).data;
        fields_.push_back({int(i), d.f(data_offset::Position), d.f(data_offset::Size), d.f(data_offset::Size + 1)});
    }
    show(page);
}

void CreditsScreen::show(PackagePlayer& page) {
    size_t used = 0;
    for (const Line& line : lines_) {
        const float y = kStart + line.y - scrolled_;
        if (y < kTop) continue;
        if (y > kStart || used >= fields_.size()) break;
        const Field& f = fields_[used++];
        page.set_text(f.object, line.text);
        // 0xa0cfe9f2 für Überschriften, 0xc8549ab4 für Namen.
        if (line.header)
            page.set_color(f.object, 0xcf, 0xe9, 0xf2);
        else
            page.set_color(f.object, 0x54, 0x9a, 0xb4);
        page.place(f.object, f.x, y, f.width, f.height, line.header ? 0xa0 : 0xc8);
        page.set_visible(f.object, true);
    }
    for (; used < fields_.size(); ++used) page.set_visible(fields_[used].object, false);
}

void CreditsScreen::update(float dt_ms, PackagePlayer& page) {
    scrolled_ += kSpeed * dt_ms / 1000.0f;
    show(page);
}

float CreditsScreen::seconds_left() const {
    const float left = total_ + kStart - kTop - scrolled_;
    return left > 0 ? left / kSpeed : 0.0f;
}

}  // namespace nfsu::frontend
