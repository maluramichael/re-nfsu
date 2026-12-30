// Sounds of the garage that depend on the entry or on what is on the car. Played by the pages themselves in the
// original, not by the table of the screens (screen_sounds.h).
#include "frontend/garage_screens.h"

namespace nfsu::frontend {

std::optional<UiSound> GarageScreens::accept_sound() const {
    if (!shop_ || pages_.empty() || kind() != Kind::Visual) return std::nullopt;
    const std::vector<Entry> all = entries();
    if (index() >= all.size()) return std::nullopt;
    switch (all[index()].next.kind) {  // 0x505f32
        case Kind::Body:
            return UiSound::Body;
        case Kind::RimBrands:
            return UiSound::Rims;
        case Kind::Accessories:
            return UiSound::Accessories;
        case Kind::PaintMod:
            return UiSound::Paint;
        case Kind::DecalZones:
            return UiSound::Decals;
        case Kind::VinylLayers:
            return UiSound::Vinyls;
        default:
            return std::nullopt;
    }
}

std::optional<UiSound> GarageScreens::extra_sound() const {
    if (!shop_ || pages_.empty()) return std::nullopt;
    const Page& p = pages_.back();
    if (p.kind == Kind::Paint && p.vinyl_layer < 0 && shop_->paint_groups(p.area).size() > 1)
        return UiSound::PaintGroup;  // 0x4db87a
    if (p.kind != Kind::VinylLayers) return std::nullopt;
    // A layer without a vinyl or one without colours refuses (0x4e35ea, 0x4e3634), else 0x4e365c.
    const CarPart* vinyl = livery().layer_vinyl(int(p.index));
    return vinyl && vinyl_remap_colours(*vinyl) > 0 ? UiSound::Choose : UiSound::Refused;
}

}  // namespace nfsu::frontend
