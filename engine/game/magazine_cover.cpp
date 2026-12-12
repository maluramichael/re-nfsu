#include "game/magazine_cover.h"

#include <algorithm>
#include <optional>
#include <string>

#include "core/hash.h"
#include "core/xorshift.h"
#include "game/magazines.h"

namespace nfsu {

namespace {

// Eine Wahl aus einer Liste der Variante (0x51a9c3 ff.): Anzahl 0 nimmt den ersten Eintrag ohne Zufall. Der
// gelesene Index -1 landet im Original beim ersten Satz der Tabelle, außer beim Modell (kein Modellfoto).
int pick(const CoverVariant& v, int list, uint32_t& rng) {
    const int32_t n = v.count[size_t(list)];
    const uint32_t r = n > 0 ? xorshift_next(rng) % uint32_t(n) : 0;
    return v.index[size_t(list)][std::min<size_t>(r, kCoverListCapacity - 1)];
}

// Die Magazinmarken: Stamm der Variantennamen und der Rest des Texturnamens.
struct Brand {
    const char* variant;
    const char* icon;
};
constexpr Brand kBrands[] = {{"MODIFIED_MAG", "MODIFIEDMAG"},
                             {"SPORT_COMPACT_CAR", "SPORTCOMPACTCAR"},
                             {"CHROM_AND_FLAMMEN", "CHROM"},
                             {"TURBO", "TURBOHIGHTECH"},
                             {"IMPORT_TUNER", "IMPORTTUNER"},
                             {"IMPORT_RACER", "IMPORTRACER"},
                             {"SUPER_STREET", "SUPERSTREET"},
                             {"HOT4S", "HOT"},
                             {"STUFF", "STUFF"},
                             {"AUTOPRESS", "AUTOPRESS"},
                             {"MAXI_TUNING", "MAXI"},
                             {"OPTION", "OPTION"},
                             {"ELABORARE", "ELABORARE"},
                             {"DUB", "DUB"}};

}  // namespace

uint32_t magazine_icon_texture(const MagazineCoverData& data, int slot) {
    if (slot < 0 || slot >= kMagazineSlots) return 0;
    // Tabelle 7 ist nach Plätzen geordnet.
    if (size_t(slot) >= data.slots.size() || data.slots[size_t(slot)].variants.empty()) return 0;
    const int v = data.slots[size_t(slot)].variants.front();
    if (v < 0 || size_t(v) >= data.variants.size()) return 0;
    for (const Brand& b : kBrands)
        for (int n = 1; n <= 9; ++n)
            if (string_hash(std::string(b.variant) + "_" + std::to_string(n)) == data.variants[size_t(v)].name)
                return string_hash("MAG_ICONS_" + std::string(b.icon));
    return 0;
}

std::optional<CoverChoice> choose_cover(const MagazineCoverData& data, const CoverRequest& request, uint32_t& rng) {
    const uint32_t slot_name = request.slot_name;
    const auto slot =
        std::find_if(data.slots.begin(), data.slots.end(), [&](const CoverSlot& s) { return s.name == slot_name; });
    if (slot == data.slots.end() || slot->variants.empty()) return std::nullopt;
    const int n = int(slot->variants.size());
    int pos = 0;
    if (n > 1)
        pos = request.forced_variant > 0 && request.forced_variant < n ? request.forced_variant
                                                                       : int(xorshift_next(rng) % uint32_t(n));
    const int variant = slot->variants[size_t(pos)];
    if (variant < 0 || size_t(variant) >= data.variants.size()) return std::nullopt;
    const CoverVariant& v = data.variants[size_t(variant)];

    const auto name = std::find(data.names.begin(), data.names.end(), slot_name);
    CoverChoice out;
    out.name = name == data.names.end() ? -1 : int(name - data.names.begin());
    out.variant = variant;
    out.masthead = std::max(0, pick(v, 0, rng));
    out.headline = std::max(0, pick(v, 1, rng));
    out.model = pick(v, 2, rng);
    out.background = std::max(0, pick(v, 3, rng));
    out.pose = std::max(0, pick(v, 4, rng));
    return out;
}

}  // namespace nfsu
