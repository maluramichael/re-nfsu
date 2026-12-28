#pragma once
// The paint skin <AUTO>_SKIN1 of one assembled car: which door line it takes and how its layers are put together
// (CompositeSkin 0x5a9ce0). The mixing itself is in gfx/car_skin.h.
//
// Layer 0 of CompositeSkin, hood and spoiler (GetHoodSpoilerHash 0x5a9930: <AUTO>_HOOD, _SPOILER or _HOOD_SPOILER for
// the parts in slots 35 and 36), is not built: the PC data has no part for these slots and no car has one of the
// textures, so the original never draws it either (test car_hood_spoiler_layer_has_no_data).
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "assets/car_livery.h"
#include "assets/car_parts.h"
#include "assets/texture_pack.h"

namespace nfsu {

// Colour of a paint or vinyl colour part as ARGB, GLOSS in alpha.
[[nodiscard]] uint32_t car_part_argb(const CarPart& part);

// GetDoorLineHash 0x5a96b0: the texture <AUTO> + this. With a wide body its own, else the one for body kits as soon
// as a front bumper, rear bumper or body above stock is mounted.
[[nodiscard]] const char* door_line_suffix(const CarPart* wide_body, const CarPart* front_bumper,
                                           const CarPart* rear_bumper, const CarPart* body);

struct CarSkinSources {
    std::string name;  // of the skin, its hash is the texture key
    std::string vinyl_file;
    const CarPart* paint = nullptr;
    const std::vector<CarVinylLayer>* vinyls = nullptr;
    std::array<const CarPart*, 4> block_colours{};  // engine, spoiler, brake, exhaust; nullptr = the paint
    const TextureImage* door_line = nullptr;        // may be missing
    const TextureImage* door_line_mask = nullptr;
    const TextureImage* block_pattern = nullptr;  // DUMMY_SKIN1, may be missing
};

// Base colour, vinyls, door line and the four part colour blocks. What is left out is noted in problems.
[[nodiscard]] TextureImage build_car_skin(const CarSkinSources& sources, std::vector<std::string>& problems);

}  // namespace nfsu
