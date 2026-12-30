#include "frontend/car_names.h"

#include "core/hash.h"

namespace nfsu::frontend {
namespace {

std::string region_suffix(int region) {
    switch (region) {
        case int(BuildRegion::Usa):
            return "_USA";
        case int(BuildRegion::Korea):
            return "_KOREA";
        case int(BuildRegion::Europe):
        case 4:
        case 5:
            return "_EUROPE";
        default:
            return {};
    }
}

bool non_us(int region) {
    return region != int(BuildRegion::Usa) && region != 3;
}

bool european(int region) {
    return region == int(BuildRegion::Europe) || region == 4 || region == 5;
}

}  // namespace

uint32_t car_model_name_hash(const std::string& car, int region) {
    if (car == "TIBURON") {
        const std::string suffix = region_suffix(region);
        if (!suffix.empty()) return string_hash("CAR_MODEL_NAME_TIBURON" + suffix);
        return string_hash("CAR_MODEL_NAME_TIBURON");
    }
    if (car == "MIATA" && non_us(region)) return string_hash("CAR_MODEL_NAME_MX5");
    return string_hash("CAR_MODEL_NAME_" + car);
}

std::string car_manufacturer_name(const std::string& maker, const std::string& car, int region) {
    if (region != int(BuildRegion::Usa) && car == "INTEGRA") return "HONDA";
    return maker;
}

uint32_t car_manufacturer_name_hash(const std::string& maker, const std::string& car, int region) {
    return string_hash("BRAND_NAME_" + car_manufacturer_name(maker, car, region));
}

uint32_t secondary_logo_hash(const std::string& car, int region) {
    if (region == int(BuildRegion::Usa)) return string_hash("SECONDARY_LOGO_" + car);
    if (car == "INTEGRA") return string_hash("SECONDARY_LOGO_INTEGRA_HONDA");
    if (car == "TIBURON") {
        if (region == int(BuildRegion::Korea)) return string_hash("SECONDARY_LOGO_TUSCANI");
        if (european(region)) return string_hash("SECONDARY_LOGO_COUPE");
    }
    if (car == "MIATA" && non_us(region)) return string_hash("SECONDARY_LOGO_MX5");
    return string_hash("SECONDARY_LOGO_" + car);
}

}  // namespace nfsu::frontend
