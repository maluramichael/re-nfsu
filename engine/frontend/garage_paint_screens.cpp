// The colour picker of the garage (PC_ColorPicker): paint of the car and its parts, colours of the vinyls.
#include <algorithm>
#include <array>
#include <string>
#include <vector>

#include "core/log.h"
#include "frontend/career_map.h"
#include "frontend/feng_text.h"
#include "frontend/garage_screens.h"

namespace nfsu::frontend {
namespace {

constexpr uint32_t kApplyPaint = 0x1a99a17f;  // "Apply this Paint?"
constexpr uint32_t kBuyLevel2 = 0x8b02a985;   // "Buy Level 2 Paints ?"
constexpr uint32_t kBuyLevel3 = 0x77447e66;   // "Buy Level 3 Paints ?"
// Überschrift der Farbwahl je Bereich (PaintArea, 0x4d7a30).
constexpr uint32_t kAreaHeadings[kPaintAreas] = {0xdc339c44, 0xf1bd5749, 0xdb8099eb,
                                                 0x343216e4, 0x9374c3e5, 0xa6343aec};
constexpr uint32_t kVinylColourHeading = 0x92af441f;  // "Vinyl Color 1", 2..4 direkt danach

// Name der Farbgruppe (0x4d7af0).
uint32_t group_text(uint32_t brand) {
    if (brand == paint_finish(1)) return 0xa687aa13;  // "Metallic Paint"
    if (brand == paint_finish(2)) return 0xd604bd5e;  // "Pearlescent Paint"
    if (brand == vinyl_colour_brand()) return 0x3abf7e22;
    if (brand == string_hash("CALIPER")) return 0x92be98c0;
    if (brand == string_hash("HOSE")) return 0xd651f88a;
    if (brand == string_hash("RIM")) return 0x2d4daee3;
    if (brand == string_hash("MUFFLER")) return 0x40a99fd9;
    return 0xd63e2bb0;  // "Gloss Paint"
}

constexpr int kColourColumns = 10;

// Reihenfolge und Zeilen der Farbwahl: Stufe 1 hat eine Zehnerreihe, Stufe 2 zwei, Stufe 3 drei.
int first_field(int level) {
    return level <= 1 ? 1 : level == 2 ? 11 : 31;
}

struct Rgb {
    int red, green, blue;
};

// Die Pakettextur ist halbgrau (White16x16 = 0x80), deshalb die doppelte Farbe.
Rgb shown_colour(const CarPart& part) {
    auto twice = [&](uint32_t attribute) { return int(std::min(255u, part.attribute_or(attribute, 0) * 2)); };
    return {twice(car_attr::Red), twice(car_attr::Green), twice(car_attr::Blue)};
}

}  // namespace

uint32_t GarageScreens::colour_group() const {
    const Page& p = pages_.back();
    if (p.vinyl_layer >= 0) return vinyl_colour_brand();
    const std::vector<uint32_t> groups = shop_->paint_groups(p.area);
    return groups[size_t(p.finish) % groups.size()];
}

// Die höchste Stufe unter den gewählten Farben, die noch gekauft werden muss, sonst 0.
int GarageScreens::colour_level_to_buy() const {
    const Page& p = pages_.back();
    const ShopItem* item = selected();
    int level = item && item->buy_level ? item->level : 0;
    if (p.vinyl_layer >= 0)
        for (const ShopItem& i : shop_->colours(vinyl_colour_brand(), 0))
            for (int c = 0; c < p.colour; ++c)
                if (i.buy_level && i.choice == p.picked[size_t(c)]) level = std::max(level, i.level);
    return level;
}

GarageScreens::Result GarageScreens::accept_colour() {
    Page& p = pages_.back();
    const ShopItem* item = selected();
    if (!item) return Result::Stay;
    if (p.vinyl_layer >= 0) {
        p.picked[size_t(p.colour)] = item->choice;
        // Erst alle Farben wählen, dann fragen (0x4dafa0).
        if (p.colour + 1 < p.colour_count) {
            ++p.colour;
            items_valid_ = false;
            select_installed();
            return Result::Stay;
        }
    } else if (!item->buy_level && shop_->is_installed(*item)) {
        return Result::Stay;
    }
    if (const int level = colour_level_to_buy())
        ask(Ask::BuyColours, Dialog{level == 2 ? kBuyLevel2 : kBuyLevel3, true});
    else
        ask(Ask::ApplyColours, Dialog{kApplyPaint, true});
    return Result::Stay;
}

void GarageScreens::apply_colours() {
    const Page& p = pages_.back();
    if (p.vinyl_layer >= 0) {
        for (int c = 0; c < p.colour_count; ++c)
            set_part_choice(shop_->choices(), vinyl_colour_slot(p.vinyl_layer, c), p.picked[size_t(c)]);
        log_line("Garage: %s Vinylfarben Ebene %d", car().c_str(), p.vinyl_layer + 1);
    } else {
        const ShopItem* item = selected();
        if (!item || shop_->install(*item) != Purchase::Installed) return;
        log_line("Garage: %s Farbe %s in Slot %d", car().c_str(), item->part->name.c_str(), int(item->slot));
    }
    changed();
}

void GarageScreens::show_paint(PackagePlayer& page, const LanguageTable& language) {
    const Page& p = pages_.back();
    for (const char* n : {"DEBUG_STRING", "DebugPaintDisplayName", "ConduitMdITC_TT14i(76)"}) hide_prefixed(page, n);
    const bool vinyl = p.vinyl_layer >= 0;
    for (const char* n : {"VinylLayerString", "VinylLayerBox", "VinylThumbBox", "VinylThumb"})
        show_named(page, n, vinyl);
    if (vinyl) set_named_text(page, "VinylLayerString", "Layer " + std::to_string(p.vinyl_layer + 1));
    auto text = [&](const char* object, uint32_t label) {
        if (const std::u16string* s = language.find(label)) set_named_text(page, object, *s);
    };
    const uint32_t group = colour_group();
    text("ColorCategoryHeader", group_text(group));
    text("BaseColour", vinyl ? kVinylColourHeading + uint32_t(p.colour) : kAreaHeadings[int(p.area)]);
    // Wechsel der Farbgruppe nur, wenn es mehrere gibt.
    const bool switchable = !vinyl && shop_->paint_groups(p.area).size() > 1;
    set_named_text(page, "ConduitMdITC_TT14i", std::string("C"));
    show_named(page, "ConduitMdITC_TT14i", switchable);
    for (const char* n : {"Materialpick_Arrow_R", "Materialpick_Arrow_L(95)"}) show_named(page, n, switchable);

    show_colour_fields(page);
    show_colour_levels(page);
}

// 0x4dc3f0 knows the arrows around the colour and the two of the colour group. A click on a field of the table is an
// addition of ours.
GarageScreens::Click GarageScreens::point_paint(const MenuMouse& mouse, const PackagePlayer& page) {
    constexpr struct {
        const char* object;
        MenuKey key;
    } kTargets[] = {{"Colorpick_Arrow_L", MenuKey::Left},
                    {"Colorpick_Arrow_R", MenuKey::Right},
                    {"Colorpick_Arrow_UP", MenuKey::Up},
                    {"Colorpick_Arrow_DOWN", MenuKey::Down},
                    {"color_select_button", MenuKey::Accept}};
    Click c;
    for (const auto& t : kTargets)
        if (mouse.over(page, t.object)) c.key = t.key;
    if (c.key) return c;
    const bool left = mouse.over(page, "Materialpick_Arrow_L(95)");
    if (left || mouse.over(page, "Materialpick_Arrow_R")) {
        c.sound = extra_sound();
        step_finish(left ? -1 : 1);
        c.changed = true;
        return c;
    }
    const auto on_field = colour_fields();
    for (size_t f = 1; f < on_field.size(); ++f) {
        if (!on_field[f] || !mouse.over(page, "ColorElement_" + std::to_string(f))) continue;
        pages_.back().index = size_t(on_field[f] - items().data());
        c.changed = true;
        break;
    }
    return c;
}

// One field further in the table, over one empty field at most, else the frame stays (0x4dc280).
void GarageScreens::move_colour(int dx, int dy) {
    const auto on_field = colour_fields();
    const int at = int(std::find(on_field.begin() + 1, on_field.end(), selected()) - on_field.begin()) - 1;
    if (at == kColourFields) return;
    int row = at / kColourColumns, column = at % kColourColumns;
    for (int step = 0; step < 2; ++step) {
        row += dy;
        column += dx;
        if (row < 0 || row >= kColourFields / kColourColumns || column < 0 || column >= kColourColumns) return;
        if (const ShopItem* item = on_field[size_t(row * kColourColumns + column + 1)]) {
            pages_.back().index = size_t(item - items().data());
            return;
        }
    }
}

// The colour on each field of the table, nullptr for the free ones.
std::array<const ShopItem*, GarageScreens::kColourFields + 1> GarageScreens::colour_fields() const {
    std::array<int, 4> used{};
    std::array<const ShopItem*, kColourFields + 1> on_field{};
    for (const ShopItem& item : items()) {
        const int level = std::clamp(item.level, 1, 3);
        const int field = first_field(level) + used[size_t(level)]++;
        if (field <= kColourFields) on_field[size_t(field)] = &item;
    }
    return on_field;
}

// Die Farben auf ihren Feldern, der Rahmen auf der markierten.
void GarageScreens::show_colour_fields(PackagePlayer& page) const {
    const auto on_field = colour_fields();
    for (int f = 1; f <= kColourFields; ++f) {
        const ShopItem* item = on_field[size_t(f)];
        const int o = find_named(page, "ColorElement_" + std::to_string(f));
        if (o < 0) continue;
        page.set_visible(o, item != nullptr);
        if (!item) continue;
        const Rgb c = shown_colour(*item->part);
        page.set_color(o, c.red, c.green, c.blue);
        if (item != selected()) continue;
        // Rahmen "Cursor" auf das Feld, die Farbe auch in die große Anzeige.
        const ObjectData& d = page.state(size_t(o)).data;
        const int cursor = find_named(page, "Cursor");
        if (cursor >= 0) page.place(cursor, d.f(data_offset::Position), d.f(data_offset::Position + 1), 16, 16, 255);
        page.set_color(find_named(page, "CurrentColor"), c.red, c.green, c.blue);
    }
}

// Schloss über Stufe 2 und 3, solange sie nicht gekauft sind; der Preis nur an der markierten Stufe (0x4dbf90).
void GarageScreens::show_colour_levels(PackagePlayer& page) const {
    const ShopItem* item = selected();
    for (int level = 1; level <= 3; ++level) {
        const std::string n = std::to_string(level);
        const bool priced = item && item->buy_level && item->level == level;
        show_named(page, "Price_" + n, priced);
        if (priced) set_named_text(page, "Price_" + n, money(item->tag));
        show_named(page, level == 1 ? "PriceBack_01" : "Priceback_0" + n, priced);
        if (level > 1) show_named(page, "Level" + n + "Locks", !shop_->colour_level_bought(level));
    }
}

}  // namespace nfsu::frontend
