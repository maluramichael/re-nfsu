#include "game/magazine_cover.h"

#include <algorithm>
#include <optional>

#include "core/xorshift.h"

namespace nfsu {

namespace {

// Eine Wahl aus einer Liste der Variante (0x51a9c3 ff.): Anzahl 0 nimmt den ersten Eintrag ohne Zufall. Der
// gelesene Index -1 landet im Original beim ersten Satz der Tabelle, außer beim Modell (kein Modellfoto).
int pick(const CoverVariant& v, int list, uint32_t& rng) {
    const int32_t n = v.count[size_t(list)];
    const uint32_t r = n > 0 ? xorshift_next(rng) % uint32_t(n) : 0;
    return v.index[size_t(list)][std::min<size_t>(r, kCoverListCapacity - 1)];
}

}  // namespace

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
