#pragma once
#include <string>

namespace nfsu::frontend {

// Auto der Autowahl: Ordnername (CarTypeInfo +0) und Anzeigename (Hersteller +0xc0 und Name).
struct MenuCar {
    std::string name;
    std::string label;
    bool always_free = false;  // CarTypeInfo +0xc58 == 0: nie gesperrt
    int price = 0;             // CarTypeInfo +0xc7c
    std::string maker;         // CarTypeInfo +0xc0
    bool still = false;        // its picture in the row does not pulse: the cars 0x10 to 0x13 (0x4bc170)
};

}  // namespace nfsu::frontend
