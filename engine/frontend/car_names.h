#pragma once
// Names and logos of the cars as the menu asks for them (Speed.exe 1.4: GetCarModelNameHash 0x4c2a50,
// GetCarManufacturerNameHash 0x4c6970, GetSecondaryLogoHash 0x4c2b00). The build region [0x734998] picks the
// spelling: 0 USA, 1 Europe, 2 Korea, 4/5 the other non-US builds. The engine's reference build is the European
// one, like the race HUD has always used.
#include <cstdint>
#include <string>

namespace nfsu::frontend {

enum class BuildRegion : int { Usa = 0, Europe = 1, Korea = 2 };
constexpr int kBuildRegion = int(BuildRegion::Europe);

// Language hash of CAR_MODEL_NAME_<car> with the regional spelling of the TIBURON (Coupe/Tiburon/Tuscani) and the
// non-US MIATA (MX-5).
uint32_t car_model_name_hash(const std::string& car, int region = kBuildRegion);

// The maker name used for icons and texts: "HONDA" for the INTEGRA outside the US, else `maker`.
std::string car_manufacturer_name(const std::string& maker, const std::string& car, int region = kBuildRegion);
// Language hash of BRAND_NAME_<maker>; the non-US INTEGRA is sold as a HONDA.
uint32_t car_manufacturer_name_hash(const std::string& maker, const std::string& car, int region = kBuildRegion);

// Hash of the secondary logo of the car (SECONDARY_LOGO_...), including the regional TIBURON and MIATA logos and
// the HONDA logo of the INTEGRA outside the US.
uint32_t secondary_logo_hash(const std::string& car, int region = kBuildRegion);

}  // namespace nfsu::frontend
