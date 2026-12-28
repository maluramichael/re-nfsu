#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace nfsu {
struct CarTypeInfo;
class CarRatings;
}  // namespace nfsu

namespace nfsu::frontend {

// Car of the car lists: name of its folder (CarTypeInfo +0) and the name shown (maker +0xc0 and name).
struct MenuCar {
    std::string name;
    std::string label;
    uint16_t unlock_group = 0;  // CarTypeInfo +0xc58, 0 = never locked
    int price = 0;              // CarTypeInfo +0xc7c
    std::string maker;          // CarTypeInfo +0xc0
    bool still = false;         // its picture in the row does not pulse: the cars 0x10 to 0x13 (0x4bc170)
    float rating = 0;           // CarRatings::rating without parts
};

// Order of the car lists (0x4c2bc0): cars that are never locked first, then the weaker car, then the name.
void sort_menu_cars(std::vector<MenuCar>& cars);

// All cars for the player (CarTypeInfo +0xc54 == 0) with a folder of their own below Cars/, in the order of the lists.
std::vector<MenuCar> menu_cars(const std::string& data_dir, const std::vector<CarTypeInfo>& types,
                               const CarRatings& ratings);

}  // namespace nfsu::frontend
