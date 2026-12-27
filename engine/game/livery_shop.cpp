#include "game/livery_shop.h"

#include <algorithm>

#include "core/hash.h"

namespace nfsu {
namespace {

constexpr int kVinylRow = 7;  // Preiszeile (angezeigt, nicht bezahlt)
constexpr int kDecalRow = 1;  // Belohnungen der Aufkleberzonen
constexpr int kUniqueGroup = 15, kMakerGroup = 16, kBodyGroup = 17;
constexpr uint8_t kVinylType = 31, kDecalType = 58;
constexpr int kColoursPerLayer = 4;

// Namen der Gruppen 0..14 in der Belohnungstabelle (0x4e3d80), dahinter die Stufe 1..3.
const char* const kGroupRewards[] = {"TEAR",           "TEARHOODS",  "STRIPES", "STRIPESHOOD", "SPLASH",
                                     "MODERN",         "MODERNHOOD", "FLAMES",  "FLAMESHOOD",  "LIGHTNING",
                                     "LIGHTNINGHOODS", "FLAGS",      "TRIBAL",  "TRIBALHOOD",  "WILD"};
// Marken, die ohne Sponsorvertrag angeboten werden (0x51beb0).
const char* const kFreeDecals[] = {"ALPINE", "AUDIOBAHN", "KENWOOD",    "ABS",        "JSP", "EXTREMEDIMENSION",
                                   "PIAA",   "EUROLITE",  "PLASMAGLOW", "STREETGLOW", "TYC"};

// Speed.exe 1.4, IsHiddenUnique 0x4e2680: 17 Namen, deren bStringHash der Teilhash ist (CarPart +8). Es sind nicht
// die Anzeigenamen: "CUSTOM11" ist das NISMO-Vinyl.
const char* const kHiddenVinyls[] = {"SAMANTHA", "EDDIE",    "JUNKMAN",  "MELISSA",  "DDAY",     "CUSTOM33",
                                     "CUSTOM34", "CUSTOM30", "CUSTOM31", "CUSTOM32", "CUSTOM35", "CUSTOM11",
                                     "CUSTOM24", "CUSTOM27", "CUSTOM28", "CUSTOM29", "CUSTOM37"};

std::string upper(std::string s) {
    for (char& c : s)
        if (c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
    return s;
}

// Kurzname der Marke, dessen Hash der Markenhash ist; er benennt auch das Symbol. Aus dem Teilenamen gebildet
// ("APEX INTEGRATION" -> "APEXI", "NITROUS EXPRESS" -> "NX").
std::string brand_key(const CarPart& p) {
    std::vector<std::string> words;
    std::string word;
    for (char c : p.name + " ") {
        if (c == '(') break;
        if (c == ' ') {
            if (!word.empty()) words.push_back(word);
            word.clear();
        } else if (c != '.' && c != '&') {
            word += c;
        }
    }
    if (!word.empty()) words.push_back(word);
    if (words.empty()) return {};
    std::string joined, initials;
    for (const std::string& w : words) joined += w, initials += w[0];
    // "HNR" und "NX" lassen sich nicht bilden ("H&R SPRINGS", "NITROUS EXPRESS").
    std::vector<std::string> candidates{joined, words[0], initials, "HNR", "NX"};
    if (words.size() > 1) candidates.push_back(words[0] + words[1]), candidates.push_back(words[0] + words[1][0]);
    if (joined.back() == 'S') candidates.push_back(joined.substr(0, joined.size() - 1));
    for (const std::string& c : candidates)
        if (string_hash(upper(c)) == p.brand_hash) return upper(c);
    return {};
}

}  // namespace

bool vinyl_hidden(const CarPart& v) {
    if (v.slot != kVinylType) return false;
    return std::any_of(std::begin(kHiddenVinyls), std::end(kHiddenVinyls),
                       [&](const char* n) { return string_hash(n) == v.part_hash; });
}

uint8_t vinyl_layer_slot(int layer) {
    return uint8_t(int(CarSlot::VinylLayer) + kVinylMenuLayers - 1 - layer);
}

uint8_t vinyl_colour_slot(int layer, int colour) {
    const int index = vinyl_layer_slot(layer) - int(CarSlot::VinylLayer);
    return uint8_t(int(CarSlot::VinylColour) + index * kColoursPerLayer + colour);
}

std::vector<int> vinyl_groups(VinylType type) {
    switch (type) {
        case VinylType::Side:
            return {0, 2, 4, 5, 7, 9, 11, 12, 14};
        case VinylType::Hood:
            return {1, 3, 6, 8, 13};
        case VinylType::Manufacturer:
            return {kMakerGroup};
        case VinylType::Body:
            return {kBodyGroup};
        case VinylType::Unique:
            return {kUniqueGroup};
    }
    return {};
}

int vinyl_remap_colours(const CarPart& v) {
    return int(std::min(v.attribute_or(string_hash("NUMREMAPCOLOURS"), 0), uint32_t(kColoursPerLayer)));
}

uint8_t decal_zone_slot(DecalZone zone) {
    // Menüzonen 0..5 sind die Slots 20..25, die Haube liegt davor in Slot 19.
    return uint8_t(zone == DecalZone::Hood ? int(CarSlot::DecalHood) : int(CarSlot::DecalHood) + 1 + int(zone));
}

uint8_t decal_texture_slot(DecalZone zone, int place) {
    return uint8_t(int(CarSlot::DecalTexture) + (decal_zone_slot(zone) - int(CarSlot::DecalHood)) * 8 + place);
}

int decal_places(DecalZone zone, int layout) {
    switch (zone) {
        case DecalZone::Windshield:
        case DecalZone::RearWindow:
            return 1;
        case DecalZone::LeftDoor:
        case DecalZone::RightDoor:
            return 6;
        case DecalZone::LeftPanel:
        case DecalZone::RightPanel:
            return layout == 0 ? 1 : 2;
        case DecalZone::Hood:
            return layout == 0 ? 4 : 8;
    }
    return 0;
}

bool LiveryShop::reached(StyleRewardKind kind, uint32_t value) const {
    const int points = shop_.career().style_points();
    return std::any_of(rewards_.begin(), rewards_.end(), [&](const StyleReward& r) {
        return r.kind == kind && r.value == value && r.threshold <= points;
    });
}

bool LiveryShop::vinyl_unlocked(const CarPart& v) const {
    if (v.sub <= 14)
        return v.level >= 1 && v.level <= 3 &&
               reached(StyleRewardKind::VinylGroup, string_hash(kGroupRewards[v.sub] + std::to_string(int(v.level))));
    if (v.sub == kBodyGroup) {
        for (int n = 1; n <= 5; ++n)
            if (v.part_hash == string_hash(shop_.car().name + "_BODY_" + std::to_string(n)))
                return reached(StyleRewardKind::Vinyl, string_hash("ALLCARS_BODY_" + std::to_string(n)));
        return false;
    }
    return reached(StyleRewardKind::Vinyl, v.part_hash) ||
           shop_.career().garage().owned.count(Garage::owned_key(kVinylType, v.part_hash)) != 0;
}

std::vector<ShopItem> LiveryShop::vinyls(int group, int layer) const {
    std::vector<ShopItem> out;
    for (const CarPart& p : shop_.database().parts()) {
        if (p.slot != kVinylType || p.sub != group || vinyl_hidden(p)) continue;
        if (group == kBodyGroup) {
            bool mine = false;
            for (int n = 1; n <= 5; ++n)
                mine = mine || p.part_hash == string_hash(shop_.car().name + "_BODY_" + std::to_string(n));
            if (!mine) continue;
        }
        const bool open = vinyl_unlocked(p);
        const bool locks_shown = shop_.career_mode() && group != kUniqueGroup && group != kMakerGroup;
        if (!open && !locks_shown) continue;
        ShopItem i;
        i.part = &p;
        i.slot = vinyl_layer_slot(layer);
        i.choice = p.part_hash;
        i.level = p.level;
        i.locked = !open;
        if (shop_.career_mode()) i.tag = shop_.career().part_price(kVinylRow, p.level);
        out.push_back(i);
    }
    return out;
}

bool LiveryShop::group_unlocked(int group) const {
    return std::any_of(shop_.database().parts().begin(), shop_.database().parts().end(),
                       [&](const CarPart& p) { return p.slot == kVinylType && p.sub == group && vinyl_unlocked(p); });
}

bool LiveryShop::group_listed(int group) const {
    return shop_.career_mode() || group_unlocked(group);
}

bool LiveryShop::type_listed(VinylType type) const {
    for (int g : vinyl_groups(type))
        if (group_listed(g)) return true;
    return false;
}

bool LiveryShop::any_vinyl_listed() const {
    for (int t = 0; t < kVinylTypes; ++t)
        if (type_listed(VinylType(t))) return true;
    return false;
}

const CarPart* LiveryShop::vinyl(uint32_t hash) const {
    if (!hash) return nullptr;
    for (const CarPart& p : shop_.database().parts())
        if (p.slot == kVinylType && p.part_hash == hash) return &p;
    return nullptr;
}

const CarPart* LiveryShop::layer_vinyl(int layer) const {
    return vinyl(part_choice(shop_.installed(), vinyl_layer_slot(layer)));
}

// GetDefaultVinylColors 0x4d9fa0 mit der Zuordnung aus 0x4e6390.
void set_default_vinyl_colours(const CarPartDatabase& parts, CarPartChoices& choices, int layer) {
    static const char* const kDefaults[kColoursPerLayer] = {"VINYL_L1_COLOR02", "VINYL_L1_COLOR01", "VINYL_L1_COLOR03",
                                                            "VINYL_L1_COLOR04"};
    for (int c = 0; c < kColoursPerLayer; ++c)
        if (const CarPart* p = parts.find_by_name(CarSlot::BasePaint, kDefaults[c]))
            set_part_choice(choices, vinyl_colour_slot(layer, c), p->part_hash);
}

CarPartChoices LiveryShop::preview_vinyl(const ShopItem& item, int layer) const {
    CarPartChoices out = shop_.installed();
    if (!item.part || item.locked) return out;
    for (int l = 0; l < kVinylMenuLayers; ++l)
        if (part_choice(out, vinyl_layer_slot(l)) == item.choice) set_part_choice(out, vinyl_layer_slot(l), 0);
    set_part_choice(out, vinyl_layer_slot(layer), item.choice);
    if (!part_choice(out, vinyl_colour_slot(layer, 0))) set_default_vinyl_colours(shop_.database(), out, layer);
    return out;
}

bool LiveryShop::install_vinyl(const ShopItem& item, int layer) {
    if (!item.part || item.locked) return false;
    for (int l = 0; l < kVinylMenuLayers; ++l)
        if (l != layer && part_choice(shop_.installed(), vinyl_layer_slot(l)) == item.choice) remove_vinyl(l);
    CarPartChoices& choices = shop_.choices();
    set_default_vinyl_colours(shop_.database(), choices, layer);
    set_part_choice(choices, vinyl_layer_slot(layer), item.choice);
    if (shop_.career_mode()) shop_.career().garage().owned.insert(Garage::owned_key(kVinylType, item.choice));
    return true;
}

void LiveryShop::remove_vinyl(int layer) {
    CarPartChoices& choices = shop_.choices();
    set_part_choice(choices, vinyl_layer_slot(layer), 0);
    for (int c = 0; c < kColoursPerLayer; ++c) set_part_choice(choices, vinyl_colour_slot(layer, c), 0);
}

void LiveryShop::swap_layers(int a, int b) {
    CarPartChoices& choices = shop_.choices();
    auto swap = [&](uint8_t x, uint8_t y) {
        const uint32_t vx = part_choice(choices, x), vy = part_choice(choices, y);
        set_part_choice(choices, x, vy);
        set_part_choice(choices, y, vx);
    };
    swap(vinyl_layer_slot(a), vinyl_layer_slot(b));
    for (int c = 0; c < kColoursPerLayer; ++c) swap(vinyl_colour_slot(a, c), vinyl_colour_slot(b, c));
}

bool LiveryShop::zone_unlocked(DecalZone zone) const {
    switch (zone) {
        case DecalZone::Windshield:
        case DecalZone::RearWindow:
            return true;
        case DecalZone::Hood:
            return shop_.career().part_unlocked(kDecalRow, 3);
        default:
            return shop_.career().part_unlocked(kDecalRow, 2);
    }
}

bool LiveryShop::custom_hood() const {
    return part_choice(shop_.installed(), uint8_t(CarSlot::Hood)) != 0;
}

void LiveryShop::remove_hood() {
    set_part_choice(shop_.choices(), uint8_t(CarSlot::Hood), 0);
}

std::vector<const CarPart*> LiveryShop::layouts(DecalZone zone) const {
    std::vector<const CarPart*> out = shop_.database().parts_for(shop_.car().hash(), CarSlot(decal_zone_slot(zone)));
    // Layout 1 ist "... MEDIUM", Layout 2 "... SMALL".
    std::stable_sort(out.begin(), out.end(), [](const CarPart* a, const CarPart* b) {
        return (a->name.find("SMALL") == std::string::npos) > (b->name.find("SMALL") == std::string::npos);
    });
    return out;
}

int LiveryShop::installed_layout(DecalZone zone) const {
    const uint32_t part = part_choice(shop_.installed(), decal_zone_slot(zone));
    const std::vector<const CarPart*> all = layouts(zone);
    for (size_t i = 0; i < all.size(); ++i)
        if (all[i]->part_hash == part) return int(i);
    return -1;
}

bool LiveryShop::layout_conflicts(DecalZone zone, int layout) const {
    const int now = installed_layout(zone);
    return now >= 0 && now != layout;
}

void LiveryShop::clear_zone(DecalZone zone) {
    CarPartChoices& choices = shop_.choices();
    set_part_choice(choices, decal_zone_slot(zone), 0);
    for (int k = 0; k < 8; ++k) set_part_choice(choices, decal_texture_slot(zone, k), 0);
}

std::vector<DecalBrand> LiveryShop::decal_brands() const {
    std::vector<DecalBrand> all;
    for (const CarPart& p : shop_.database().parts()) {
        if (p.slot != kDecalType) continue;
        auto it = std::find_if(all.begin(), all.end(), [&](const DecalBrand& b) { return b.brand == p.brand_hash; });
        if (it == all.end()) {
            std::string key = brand_key(p);
            // Zwei Texturen heißen anders als die Marke, für VENOM hat FrontB.lzc keine (Platzhalter, Annahme).
            if (key == "EXTREMEDIMENSION") key += 'S';
            if (key == "HNR") key = "HANDR";
            const bool none = key.empty() || key == "VENOM";
            all.push_back({p.brand_hash, nullptr, nullptr, none ? "GENERICPLACEHOLDER" : "DECAL_ICON_" + key});
            it = all.end() - 1;
        }
        // Teilhash = Marke + "_BLACK_DECAL" oder "_WHITE_DECAL"; Extreme Dimensions heißt dort "EXTRDIMENSION".
        const uint32_t seed =
            p.brand_hash == string_hash("EXTREMEDIMENSION") ? string_hash("EXTRDIMENSION") : p.brand_hash;
        if (p.part_hash == string_hash("_BLACK_DECAL", seed))
            it->black = &p;
        else
            it->white = &p;
    }
    const uint32_t maker = string_hash(upper(shop_.car().maker));
    const bool everything = shop_.career().finished();
    std::vector<DecalBrand> out;
    for (const DecalBrand& b : all) {
        const bool free = std::any_of(std::begin(kFreeDecals), std::end(kFreeDecals),
                                      [&](const char* n) { return string_hash(n) == b.brand; });
        if (free || everything || b.brand == maker) out.push_back(b);
    }
    return out;
}

void LiveryShop::set_decal(CarPartChoices& choices, DecalZone zone, int layout, int place, const CarPart* decal) const {
    const std::vector<const CarPart*> all = layouts(zone);
    if (layout < 0 || size_t(layout) >= all.size()) return;
    if (part_choice(choices, decal_zone_slot(zone)) != all[size_t(layout)]->part_hash) {
        for (int k = 0; k < 8; ++k) set_part_choice(choices, decal_texture_slot(zone, k), 0);
        set_part_choice(choices, decal_zone_slot(zone), all[size_t(layout)]->part_hash);
    }
    set_part_choice(choices, decal_texture_slot(zone, place), decal ? decal->part_hash : 0);
    bool any = false;
    for (int k = 0; k < 8; ++k) any = any || part_choice(choices, decal_texture_slot(zone, k)) != 0;
    if (!any) set_part_choice(choices, decal_zone_slot(zone), 0);
}

CarPartChoices LiveryShop::preview_decal(DecalZone zone, int layout, int place, const CarPart* decal) const {
    CarPartChoices out = shop_.installed();
    set_decal(out, zone, layout, place, decal);
    return out;
}

void LiveryShop::install_decal(DecalZone zone, int layout, int place, const CarPart* decal) {
    set_decal(shop_.choices(), zone, layout, place, decal);
}

}  // namespace nfsu
