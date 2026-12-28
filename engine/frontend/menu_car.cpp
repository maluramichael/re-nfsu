#include "frontend/menu_car.h"

#include <algorithm>
#include <tuple>

#include "assets/car_parts.h"
#include "core/file.h"
#include "game/car_trade.h"

namespace nfsu::frontend {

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
        car.label = t.maker.empty() ? t.name : t.maker + " " + t.name;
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

}  // namespace nfsu::frontend
