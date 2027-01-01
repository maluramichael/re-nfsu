#pragma once
// The brand packages of the performance shop, FrontB chunk 0x34a0a (Speed.exe 1.4: loader 0x5a02c0, lookup 0x5a0220).
// Every level of a path is offered in several packages, they differ in the names on the page only. The turbo is the
// exception: its brand picks the sound (docs/module-audio/driving.md, "Turbo").
#include <cstdint>
#include <vector>

#include "assets/chunk.h"

namespace nfsu {

struct PartPackage {
    int path = 0;                 // UpgradeSpec path, 3 = turbo
    int level = 0;                // 1..3
    int number = 0;               // from 1, "Brand Package 1"
    std::vector<uint8_t> brands;  // NN of the language texts BRAND_NN
};

// In the order of the file. Throws when a record names more brands than it has room for.
std::vector<PartPackage> load_part_packages(const ChunkFile& frontb);
// What the shop offers for this level, in the order of the file.
std::vector<PartPackage> packages_for(const std::vector<PartPackage>& packages, int path, int level);

}  // namespace nfsu
