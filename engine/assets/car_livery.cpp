#include "assets/car_livery.h"

#include <algorithm>

namespace nfsu {
namespace {

constexpr int kFirstDecalSlot = 19;      // DECAL_HOOD
constexpr int kLastDecalSlot = 29;       // WIDEBODY_DECAL_RIGHT_QUARTER
constexpr int kFirstWideDecalSlot = 26;  // WIDEBODY_DECAL_LEFT_DOOR
constexpr int kFirstVinylSlot = 31;      // VINYL_LAYER0
constexpr int kVinylLayers = 4;
constexpr int kFirstVinylColourSlot = 42;  // VINYL_COLOUR0_0, vier je Ebene
constexpr int kColoursPerLayer = 4;
constexpr int kFirstDecalTexSlot = 59;  // DECAL_HOOD_TEX0, acht je Zone

// Typbyte der Records, auf die diese Slots zeigen (PresetRide::ApplyToRide 0x4b26f0).
constexpr uint8_t kPaintType = 30;  // auch Vinylfarben
constexpr uint8_t kVinylType = 31;
constexpr uint8_t kDecalTexType = 58;

uint32_t choice(const CarPartChoices& choices, int slot) {
    uint32_t value = 0;
    for (const auto& c : choices)
        if (c.first == slot) value = c.second;
    return value;
}

const CarPart* part_by_hash(const CarPartDatabase& db, uint8_t type, uint32_t hash) {
    if (!hash) return nullptr;
    for (const CarPart& p : db.parts())
        if (p.slot == type && p.part_hash == hash) return &p;
    return nullptr;
}

const CarPart* vinyl_by_texture_name(const CarPartDatabase& db, uint32_t hash) {
    if (!hash) return nullptr;
    for (const CarPart& p : db.parts())
        if (p.slot == kVinylType && p.attribute_or(car_attr::TextureName, 0) == hash) return &p;
    return nullptr;
}

}  // namespace

int car_decal_zone(int slot) {
    if (slot < kFirstDecalSlot || slot > kLastDecalSlot) return -1;
    return slot < kFirstWideDecalSlot ? slot - kFirstDecalSlot : slot - (kFirstDecalSlot + 4);
}

CarDecalTextures car_decal_textures(const CarPartDatabase& db,
                                    const std::array<const CarPart*, kDecalZones>& zone_parts, bool has_hood,
                                    const CarPartChoices& choices) {
    CarDecalTextures out{};
    for (int zone = 0; zone < kDecalZones; ++zone) {
        const CarPart* area = zone_parts[zone];
        if (!area || (zone == 0 && !has_hood)) continue;
        uint32_t size = 0, shape = 0;
        if (!area->attribute(string_hash("SIZE"), size) || !area->attribute(string_hash("SHAPE"), shape)) continue;
        const char* suffix = nullptr;
        for (const char* name : {"SQUARE", "RECT", "WIDE"})
            if (shape == string_hash(name)) suffix = name;
        if (!suffix) continue;  // kommt in den Daten nicht vor
        for (int k = 0; k < kDecalsPerZone; ++k) {
            const CarPart* brand =
                part_by_hash(db, kDecalTexType, choice(choices, kFirstDecalTexSlot + zone * kDecalsPerZone + k));
            uint32_t name = 0;
            if (brand && brand->attribute(string_hash("NAME"), name))
                out[zone][k] = string_hash(std::string("_") + suffix, name);
        }
    }
    return out;
}

std::vector<CarVinylLayer> car_vinyl_layers(const CarPartDatabase& db, const std::string& car,
                                            const CarPartChoices& choices) {
    std::vector<CarVinylLayer> out;
    for (int i = 0; i < kVinylLayers; ++i) {
        const CarPart* part = vinyl_by_texture_name(db, choice(choices, kFirstVinylSlot + i));
        if (!part) continue;
        if (std::any_of(out.begin(), out.end(), [&](const CarVinylLayer& l) { return l.part == part; })) continue;
        uint32_t name_offset = 0;
        if (!part->attribute(string_hash("TEXTURE"), name_offset)) continue;
        CarVinylLayer layer;
        layer.part = part;
        layer.texture = car + "_" + db.string_at(name_offset);
        layer.remap = part->attribute_or(string_hash("REMAP"), 0) != 0;
        for (int c = 0; c < static_cast<int>(layer.colours.size()); ++c)
            layer.colours[c] =
                part_by_hash(db, kPaintType, choice(choices, kFirstVinylColourSlot + i * kColoursPerLayer + c));
        out.push_back(std::move(layer));
    }
    return out;
}

}  // namespace nfsu
