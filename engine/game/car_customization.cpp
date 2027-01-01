#include "game/car_customization.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <istream>
#include <sstream>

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

constexpr int kTopLevel = 3;

bool is_stock(const PerformanceLevels& levels) {
    return levels == PerformanceLevels();
}

std::string level_list(const PerformanceLevels& levels) {
    std::string out;
    for (const int level : levels) out += " " + std::to_string(level);
    return out;
}

bool read_levels(std::istream& in, PerformanceLevels& out) {
    return std::all_of(out.begin(), out.end(),
                       [&](int& level) { return (in >> level) && level >= 0 && level <= kTopLevel; });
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
           std::all_of(rides.begin(), rides.end(), [](const auto& r) { return r.second.empty(); }) &&
           std::all_of(ride_levels.begin(), ride_levels.end(), [](const auto& r) { return is_stock(r.second); }) &&
           std::none_of(presets.begin(), presets.end(), [](const auto& p) { return p.has_value(); });
}

void Garage::store_preset(size_t slot, const std::string& car) {
    const auto parts = rides.find(car);
    const auto levels = ride_levels.find(car);
    const auto brand = turbo_brands.find(car);
    presets.at(slot) = CustomCarPreset{car, parts == rides.end() ? CarPartChoices() : parts->second,
                                       levels == ride_levels.end() ? PerformanceLevels() : levels->second,
                                       brand == turbo_brands.end() ? 0 : brand->second};
}

std::optional<std::string> Garage::restore_preset(size_t slot) {
    const std::optional<CustomCarPreset>& preset = presets.at(slot);
    if (!preset) return std::nullopt;
    rides[preset->car] = preset->parts;
    ride_levels[preset->car] = preset->levels;
    if (preset->turbo_brand)
        turbo_brands[preset->car] = preset->turbo_brand;
    else
        turbo_brands.erase(preset->car);
    return preset->car;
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
    for (const auto& [car, levels] : ride_levels)
        if (!is_stock(levels)) out += "ridelevels " + car + level_list(levels) + "\n";
    for (const auto& [car, brand] : turbo_brands) out += "rideturbobrand " + car + " " + std::to_string(brand) + "\n";
    if (paint_levels) out += "paintlevels " + std::to_string(int(paint_levels)) + "\n";
    for (size_t slot = 0; slot < presets.size(); ++slot) {
        const std::optional<CustomCarPreset>& p = presets[slot];
        if (p)
            out += "preset " + std::to_string(slot) + " " + p->car + " " + std::to_string(p->turbo_brand) + " " +
                   part_list(p->parts) + level_list(p->levels) + "\n";
    }
    return out;
}

// slot, car, turbo brand, parts and, since the levels are stored, the levels
static bool read_preset(std::istream& in, std::array<std::optional<CustomCarPreset>, kPresetSlots>& presets) {
    size_t slot = 0;
    std::string parts;
    CustomCarPreset preset;
    if (!(in >> slot >> preset.car >> preset.turbo_brand >> parts) || slot >= presets.size() ||
        preset.turbo_brand < 0 || preset.turbo_brand > UINT8_MAX || !parse_part_list(parts, preset.parts))
        return false;
    if (!(in >> std::ws).eof() && !read_levels(in, preset.levels)) return false;
    presets[slot] = std::move(preset);
    return true;
}

bool Garage::load_line(const std::string& key, std::istream& in, bool& known) {
    known = key == "parts" || key == "owned" || key == "ride" || key == "ridelevels" || key == "paintlevels" ||
            key == "brands" || key == "rideturbobrand" || key == "preset";
    if (!known) return true;
    std::string car, text;
    if (key == "preset") return read_preset(in, presets);
    if (key == "ridelevels") return (in >> car) && read_levels(in, ride_levels[car]);
    if (key == "paintlevels") {
        int bits = 0;
        if (!(in >> bits) || bits < 0 || bits > 3) return false;
        paint_levels = uint8_t(bits);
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
