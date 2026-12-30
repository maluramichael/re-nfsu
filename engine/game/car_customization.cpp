#include "game/car_customization.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <istream>
#include <sstream>
#include <vector>

namespace nfsu {
namespace {

std::string entry(uint64_t slot, uint32_t hash) {
    char text[24];
    std::snprintf(text, sizeof(text), "%u:%08x", unsigned(slot), unsigned(hash));
    return text;
}

std::string list(const CarPartChoices& choices) {
    std::string out;
    for (const auto& [slot, hash] : choices) out += (out.empty() ? "" : ",") + entry(slot, hash);
    return out;
}

// "slot:hex,slot:hex"; false bei allem anderen.
bool parse(const std::string& text, CarPartChoices& out) {
    std::istringstream in(text);
    std::string item;
    while (std::getline(in, item, ',')) {
        const size_t colon = item.find(':');
        if (colon == std::string::npos) return false;
        char* end = nullptr;
        const unsigned long slot = std::strtoul(item.c_str(), &end, 10);
        if (end != item.c_str() + colon || slot > 0xff) return false;
        const unsigned long hash = std::strtoul(item.c_str() + colon + 1, &end, 16);
        if (*end != '\0' || hash == 0) return false;
        out.emplace_back(uint8_t(slot), uint32_t(hash));
    }
    return true;
}

// "hex,hex"; false for anything else.
bool parse_brands(const std::string& text, std::set<uint32_t>& out) {
    std::istringstream in(text);
    std::string item;
    while (std::getline(in, item, ',')) {
        const bool hex = item.find_first_not_of("0123456789abcdef") == std::string::npos;
        if (item.empty() || item.size() > 8 || !hex) return false;
        out.insert(static_cast<uint32_t>(std::strtoul(item.c_str(), nullptr, 16)));
    }
    return true;
}

bool parse_int_token(const std::string& text, int& out) {
    std::istringstream in(text);
    char extra = 0;
    return (in >> out) && !(in >> extra);
}

}  // namespace

std::string part_list(const CarPartChoices& choices) {
    return choices.empty() ? "-" : list(choices);
}

bool parse_part_list(const std::string& text, CarPartChoices& out) {
    return text == "-" || parse(text, out);
}

uint32_t part_choice(const CarPartChoices& choices, uint8_t slot) {
    for (const auto& [s, hash] : choices)
        if (s == slot) return hash;
    return 0;
}

void set_part_choice(CarPartChoices& choices, uint8_t slot, uint32_t hash) {
    choices.erase(std::remove_if(choices.begin(), choices.end(), [&](const auto& c) { return c.first == slot; }),
                  choices.end());
    if (hash) choices.emplace_back(slot, hash);
    std::sort(choices.begin(), choices.end());
}

bool Garage::empty() const {
    return career.empty() && owned.empty() && brands.empty() && turbo_brands.empty() && paint_levels == 0 &&
           rides.empty() && ride_levels.empty() &&
           std::all_of(presets.begin(), presets.end(), [](const CarPresetRecord& p) { return p.empty(); });
}

void Garage::new_career() {
    career.clear();
    owned.clear();
    brands.clear();
    paint_levels = 0;
}

std::string Garage::save() const {
    std::string out;
    if (!career.empty()) out += "parts " + list(career) + "\n";
    if (!owned.empty()) {
        std::string keys;
        for (uint64_t k : owned) keys += (keys.empty() ? "" : ",") + entry(k >> 32, uint32_t(k));
        out += "owned " + keys + "\n";
    }
    if (!brands.empty()) {
        out += "brands";
        char separator = ' ';
        for (const uint32_t brand : brands) {
            char text[16];
            std::snprintf(text, sizeof(text), "%c%08x", separator, unsigned(brand));
            out += text;
            separator = ',';
        }
        out += "\n";
    }
    for (const auto& [car, parts] : rides)
        if (!parts.empty()) out += "ride " + car + " " + list(parts) + "\n";
    for (const auto& [car, levels] : ride_levels) {
        if (std::all_of(levels.begin(), levels.end(), [](uint8_t v) { return v == 0; })) continue;
        out += "ridelevels " + car;
        for (const uint8_t v : levels) out += " " + std::to_string(int(v));
        out += "\n";
    }
    for (int slot = 0; slot < kPresetSlots; ++slot) {
        const CarPresetRecord& p = presets[size_t(slot)];
        if (p.empty()) continue;
        out += "preset " + std::to_string(slot) + " " + p.car + " " + part_list(p.parts);
        for (const uint8_t v : p.levels) out += " " + std::to_string(int(v));
        out += " " + std::to_string(p.turbo_brand) + "\n";
    }
    for (const auto& [car, brand] : turbo_brands) out += "rideturbobrand " + car + " " + std::to_string(brand) + "\n";
    if (paint_levels) out += "paintlevels " + std::to_string(int(paint_levels)) + "\n";
    return out;
}

bool Garage::load_line(const std::string& key, std::istream& in, bool& known) {
    known = key == "parts" || key == "owned" || key == "ride" || key == "ridelevels" || key == "preset" ||
            key == "paintlevels" || key == "brands" || key == "rideturbobrand";
    if (!known) return true;
    std::string car, text;
    if (key == "paintlevels") {
        int bits = 0;
        if (!(in >> bits) || bits < 0 || bits > 3) return false;
        paint_levels = uint8_t(bits);
        return true;
    }
    if (key == "ridelevels") {
        if (!(in >> car)) return false;
        std::array<uint8_t, 11> levels{};
        for (uint8_t& v : levels) {
            int n = 0;
            if (!(in >> n) || n < 0 || n > 4) return false;
            v = uint8_t(n);
        }
        ride_levels[car] = levels;
        return true;
    }
    if (key == "preset") {
        // Current format: preset <slot> <car> <parts> <11 levels> <brand>; older saves from before the levels
        // were stored: preset <slot> <car> <brand> <parts>.
        std::string rest;
        std::getline(in, rest);
        std::istringstream line(rest);
        std::vector<std::string> tokens;
        for (std::string token; line >> token;) tokens.push_back(std::move(token));
        if (tokens.size() != 4 && tokens.size() != 15) return false;
        int slot = -1, brand = 0;
        if (!parse_int_token(tokens[0], slot) || slot < 0 || slot >= kPresetSlots || tokens[1].empty()) return false;
        CarPresetRecord p;
        p.car = tokens[1];
        size_t parts_at = 2, brand_at = 3;
        if (tokens.size() == 15) {
            brand_at = 14;
            for (size_t i = 0; i < p.levels.size(); ++i) {
                int n = 0;
                if (!parse_int_token(tokens[3 + i], n) || n < 0 || n > 4) return false;
                p.levels[i] = uint8_t(n);
            }
        } else {
            parts_at = 3;
            brand_at = 2;
        }
        if (!parse_part_list(tokens[parts_at], p.parts) || !parse_int_token(tokens[brand_at], brand) || brand < 0 ||
            brand > UINT8_MAX)
            return false;
        p.turbo_brand = brand;
        presets[size_t(slot)] = std::move(p);
        return true;
    }
    if (key == "rideturbobrand") {
        int brand = 0;
        if (!(in >> car >> brand) || brand <= 0 || brand > UINT8_MAX) return false;
        turbo_brands[car] = brand;
        return true;
    }
    if (key == "ride" && !(in >> car)) return false;
    if (!(in >> text)) return false;
    if (key == "brands") return parse_brands(text, brands);
    CarPartChoices parts;
    if (!parse(text, parts)) return false;
    if (key == "parts")
        this->career = std::move(parts);
    else if (key == "ride")
        rides[car] = std::move(parts);
    else
        for (const auto& [slot, hash] : parts) owned.insert(owned_key(slot, hash));
    return true;
}

}  // namespace nfsu
