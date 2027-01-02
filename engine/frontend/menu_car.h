#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "assets/car_livery.h"

namespace nfsu {
struct CarPreset;
struct CarTypeInfo;
struct StyleReward;
class CarRatings;
}  // namespace nfsu

namespace nfsu::frontend {

enum class MenuCarKind {
    Customizable,  // the player's own, with the parts from CUSTOMIZE RIDE
    ReadyMade,     // reward for style points, tuned by the makers of the game
    Online,        // ready-made, only for races online
    Career,        // the car of the running career
};

// Car of the car lists: name of its folder (CarTypeInfo +0) and the name shown (maker +0xc0 and name).
struct MenuCar {
    std::string name;
    std::string label;
    uint16_t unlock_group = 0;  // CarTypeInfo +0xc58, 0 = never locked
    int price = 0;              // CarTypeInfo +0xc7c
    std::string maker;          // CarTypeInfo +0xc0
    bool still = false;         // its picture in the row does not pulse: the cars 0x10 to 0x13 (0x4bc170)
    float rating = 0;           // CarRatings::rating without parts
    MenuCarKind kind = MenuCarKind::Customizable;
    int style_points = 0;  // ReadyMade: open from this total on
    CarPartChoices parts;  // ReadyMade and Online: what the preset puts on the car
    uint32_t preset = 0;   // hash of that preset
    int type = 0;          // CarTypeInfo::index
};

// Language label of the model (0x4c2a50). The original spells TIBURON, MIATA and INTEGRA by the region it was built
// for; no game file names that region, so names and logos are those of the USA (docs/frontend/autowahl.md, "Regions").
uint32_t car_model_label(const std::string& car);

// Order of the car lists (0x4c2bc0): cars that are never locked first, then the weaker car, then the name.
void sort_menu_cars(std::vector<MenuCar>& cars);

// All cars for the player (CarTypeInfo +0xc54 == 0) with a folder of their own below Cars/, in the order of the lists.
std::vector<MenuCar> menu_cars(const std::string& data_dir, const std::vector<CarTypeInfo>& types,
                               const CarRatings& ratings);

// The cars the original adds to the sorted ones (table filled by 0x4ac220), all with their parts from the presets of
// FrontB: one per reward of the kind SponsorCar in the order of the rewards, then the three for online races in the
// order the list shows them. Presets of cars that are not in `cars` are left out.
std::vector<MenuCar> ready_made_cars(const std::vector<MenuCar>& cars, const std::vector<CarPreset>& presets,
                                     const std::vector<StyleReward>& rewards);

}  // namespace nfsu::frontend
