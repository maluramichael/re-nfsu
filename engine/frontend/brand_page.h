#pragma once
// The brands of a performance part, MU_GaragePerformanceBrand.fng (GaragePerfBrandPackage, Speed.exe 1.4: 0x50b6e0,
// texts 0x50b9e0, keys 0x50bc10). Comes between the choice of a level and the question whether to buy or install it.
#include <cstddef>
#include <cstdint>
#include <vector>

#include "assets/part_packages.h"
#include "frontend/feng_player.h"
#include "frontend/language.h"

namespace nfsu::frontend {

class BrandPage {
public:
    // Starts on the first package.
    void open(std::vector<PartPackage> packages);
    void move(int step);
    void show(PackagePlayer& page, const LanguageTable& language) const;
    // The bar behind the row of icons: no arrow where the list ends, it does not wrap.
    void show_arrows(PackagePlayer& bar) const;
    // Brand of the chosen package that counts for the sound of a turbo: the last one it names (0x50bcc0), 0 = none.
    int brand() const;
    // NN of the texts BRAND_NN of the chosen package.
    std::vector<uint8_t> brands() const;
    size_t index() const { return index_; }

private:
    std::vector<PartPackage> packages_;
    size_t index_ = 0;
};

}  // namespace nfsu::frontend
