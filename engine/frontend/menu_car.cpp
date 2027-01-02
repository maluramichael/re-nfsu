#include "frontend/menu_car.h"

#include <algorithm>
#include <optional>
#include <tuple>

#include "assets/car_parts.h"
#include "assets/car_presets.h"
#include "assets/style_rewards.h"
#include "core/file.h"
#include "core/hash.h"
#include "game/car_trade.h"

namespace nfsu::frontend {
namespace {

// Names of the presets in 0x4ac220. Each goes to the front of the list (0x4bc4ab), so the last one is the first.
constexpr const char* kOnlinePresets[] = {"ONLINE_CELICA", "ONLINE_NEON", "ONLINE_RX7"};

std::optional<MenuCar> preset_car(const std::vector<MenuCar>& cars, const CarPreset* preset, MenuCarKind kind) {
    if (!preset) return std::nullopt;
    const auto base = std::find_if(cars.begin(), cars.end(), [&](const MenuCar& c) { return c.name == preset->car; });
    if (base == cars.end()) return std::nullopt;
    MenuCar car = *base;
    car.kind = kind;
    car.parts = preset->parts;
    car.preset = preset->hash;
    return car;
}

}  // namespace

uint32_t car_model_label(const std::string& car) {
    return string_hash("CAR_MODEL_NAME_" + car + (car == "TIBURON" ? "_USA" : ""));
}

void sort_menu_cars(std::vector<MenuCar>& cars) {
    std::sort(cars.begin(), cars.end(), [](const MenuCar& a, const MenuCar& b) {
        return std::tie(a.unlock_group, a.rating, a.name) < std::tie(b.unlock_group, b.rating, b.name);
    });
}

std::vector<MenuCar> menu_cars(const std::string& data_dir, const std::vector<CarTypeInfo>& types,
                               const CarRatings& ratings) {
    std::vector<MenuCar> cars;
    for (size_t i = 0; i < types.size(); ++i) {
        const CarTypeInfo& t = types[i];
        if (t.is_traffic() || !file_exists(path_join(path_join(path_join(data_dir, "Cars"), t.name), "GEOMETRY.BIN")))
            continue;
        MenuCar car;
        car.name = t.name;
        car.type = t.index;
        car.label = t.label();
        car.unlock_group = t.unlock_group;
        car.price = t.price;
        car.maker = t.maker;
        car.still = i >= 0x10 && i <= 0x13;
        // The rating stays that of the car without parts: 0x4acb90 writes it once, for a new profile.
        car.rating = ratings.rating(t.name, {});
        cars.push_back(std::move(car));
    }
    sort_menu_cars(cars);
    return cars;
}

std::vector<MenuCar> ready_made_cars(const std::vector<MenuCar>& cars, const std::vector<CarPreset>& presets,
                                     const std::vector<StyleReward>& rewards) {
    std::vector<MenuCar> out;
    for (const StyleReward& r : rewards) {
        if (r.kind != StyleRewardKind::SponsorCar) continue;
        if (std::optional<MenuCar> car = preset_car(cars, find_car_preset(presets, r.value), MenuCarKind::ReadyMade)) {
            car->style_points = r.threshold;
            out.push_back(std::move(*car));
        }
    }
    for (const char* name : kOnlinePresets)
        if (std::optional<MenuCar> car =
                preset_car(cars, find_car_preset(presets, string_hash(name)), MenuCarKind::Online))
            out.push_back(std::move(*car));
    return out;
}

}  // namespace nfsu::frontend
