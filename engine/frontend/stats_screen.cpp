#include "frontend/stats_screen.h"

#include <cstdio>
#include <vector>

#include "frontend/feng_hash.h"
#include "frontend/feng_text.h"
#include "frontend/rank_screen.h"

namespace nfsu::frontend {
namespace {
// Überschrift je Seite (Hashes in StatsScreen 0x4ea210) und das Textobjekt, das FUN_00495f00 setzt.
constexpr uint32_t kTitleLabels[StatsScreen::kPages] = {0xd14b7fcd, 0x817e429a, 0x8d9a96d8, 0x40ed9413, 0xdda5e29e};
constexpr uint32_t kMileageLabel = 0x78eff98f;
constexpr float kMetersToKm = 0.001f;  // 0x6cc8bc
constexpr float kKmToMiles = 0.6213f;  // 0x6cc928

struct Row {
    uint32_t label;
    std::string value;
};

std::string number(int v) {
    return std::to_string(v);
}

std::vector<Row> kind_rows(const KindStats& k, const uint32_t (&labels)[3]) {
    return {{labels[0], number(k.starts)}, {labels[1], number(k.wins)}, {labels[2], number(k.style)}};
}

std::string numbered(const char* prefix, int row) {
    char name[32];
    std::snprintf(name, sizeof(name), "%s_%02d", prefix, row);
    return name;
}
}  // namespace

void StatsScreen::set_source(const RaceStats* stats, const LanguageTable* language, bool miles) {
    stats_ = stats;
    language_ = language;
    miles_ = miles;
}

void StatsScreen::open(PackagePlayer& page) {
    page_ = 0;
    show(page);
}

bool StatsScreen::move(int dx, PackagePlayer& page) {
    const int next = page_ + dx < 0 ? 0 : (page_ + dx >= kPages ? kPages - 1 : page_ + dx);
    if (next == page_) return false;
    page_ = next;
    show(page);
    return true;
}

std::string StatsScreen::label_text(const PackagePlayer& page, int row) {
    const int o = find_named(page, numbered("STATSTYPE_DATA", row));
    return o < 0 ? std::string() : to_utf8(page.state(size_t(o)).text);
}

std::string StatsScreen::value_text(const PackagePlayer& page, int row) {
    const int o = find_named(page, numbered("STATS_DATA", row));
    return o < 0 ? std::string() : to_utf8(page.state(size_t(o)).text);
}

void StatsScreen::show(PackagePlayer& page) {
    show_named(page, "mouse_over_l", page_ != 0);
    show_named(page, "mouse_over_r", page_ != kPages - 1);
    const int title = page.package().find_object(RankScreen::kTitleObject);
    if (title >= 0) page.set_label(title, kTitleLabels[page_]);
    const RaceStats empty;
    const RaceStats& s = stats_ ? *stats_ : empty;
    std::vector<Row> rows;
    switch (page_) {
        case 0:
            rows = kind_rows(s.kind[0], {0x7fb43183, 0x6480e3c3, 0xeaaffd6f});
            break;
        case 1:
            rows = kind_rows(s.kind[1], {0x836a10f0, 0xb86e03f0, 0xe39cfa9c});
            break;
        case 2:
            rows = kind_rows(s.kind[2], {0x74c345ee, 0x3f59e16e, 0xe855761a});
            rows.push_back({0x49250a46, number(s.totaled)});  // "Times Totaled:"
            break;
        case 3:
            rows = kind_rows(s.kind[3], {0x2ce41d89, 0x269a1649, 0xfcfe55f5});
            break;
        default: {
            char miles[32];
            std::snprintf(miles, sizeof(miles), "%3.2f", s.meters * kMetersToKm * (miles_ ? kKmToMiles : 1.0f));
            int style = 0;
            for (const KindStats& k : s.kind) style += k.style;
            rows = {{0x0e67ada1, number(s.starts())}, {0x994ac061, number(s.wins())},
                    {0xfdc2f7d9, number(s.losses())}, {0x35d89f9c, number(s.win_percent())},
                    {kMileageLabel, miles},           {0x32429d3d, number(style)}};
            break;
        }
    }
    for (int row = 1; row <= kRows; ++row) {
        const bool used = size_t(row) <= rows.size();
        const std::u16string* text = used && language_ ? language_->find(rows[size_t(row) - 1].label) : nullptr;
        set_named_text(page, numbered("STATSTYPE_DATA", row), text ? to_utf8(*text) : std::string());
        set_named_text(page, numbered("STATS_DATA", row), used ? rows[size_t(row) - 1].value : std::string());
    }
}

}  // namespace nfsu::frontend
