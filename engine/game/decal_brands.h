#pragma once
// Brands of the decals. A purchase in the shop opens the decals of its brands (Speed.exe 1.4: marked at 0x50bcc5,
// 0x50e3c8 and 0x50f808, read at 0x51beb0). docs/module-garage.md, "Decals of the bought brands".
#include <cstdint>
#include <string>

#include "assets/car_parts.h"

namespace nfsu {

// Short name whose hash is the brand of this decal ("APEX INTEGRATION" -> "APEXI"), empty when none fits. It names the
// icon too.
std::string decal_brand_key(const CarPart& decal);

// Brand hash of the decals that belong to a name from the language file (BRAND_NN), 0 = there are none. The original
// has a table from the number to the hash in the program; this goes over the names, which are the same in every
// language.
uint32_t decal_brand_named(const CarPartDatabase& parts, const std::string& name);

}  // namespace nfsu
