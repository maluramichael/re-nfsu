#include "assets/part_packages.h"

#include <algorithm>
#include <iterator>
#include <stdexcept>

namespace nfsu {
namespace {

constexpr uint32_t kPackages = 0x00034a0a;
constexpr size_t kRecordSize = 0x10;
constexpr size_t kBrandsAt = 7, kMaxBrands = kRecordSize - kBrandsAt;

}  // namespace

std::vector<PartPackage> load_part_packages(const ChunkFile& frontb) {
    std::vector<PartPackage> out;
    frontb.walk([&](const Chunk& c, int) {
        if (c.id != kPackages) return;
        const ByteView p = c.aligned_payload(frontb.bytes(), kRecordSize);
        for (size_t o = 0; o + kRecordSize <= p.size; o += kRecordSize) {
            PartPackage row;
            row.path = p.read<uint16_t>(o);
            row.level = p.read<uint16_t>(o + 2);
            row.number = p.read<uint16_t>(o + 4);
            const size_t count = p.read<uint8_t>(o + 6);
            if (count > kMaxBrands) throw std::runtime_error(frontb.name() + ": part package with too many brands");
            for (size_t i = 0; i < count; ++i) row.brands.push_back(p.read<uint8_t>(o + kBrandsAt + i));
            out.push_back(std::move(row));
        }
    });
    return out;
}

std::vector<PartPackage> packages_for(const std::vector<PartPackage>& packages, int path, int level) {
    std::vector<PartPackage> out;
    std::copy_if(packages.begin(), packages.end(), std::back_inserter(out),
                 [&](const PartPackage& p) { return p.path == path && p.level == level; });
    return out;
}

}  // namespace nfsu
