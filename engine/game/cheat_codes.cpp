#include "game/cheat_codes.h"

#include <array>

#include "core/hash.h"

namespace nfsu {
namespace {

constexpr size_t kTypedCharacters = 32;  // ring buffer at 0x737670

enum class CheatKind : uint8_t { Car, VisualLevel, PerformanceLevel, Tracks, DriftPhysics, ReadyMadeCar };

struct CheatCode {
    std::string_view text;
    CheatKind kind;
    uint32_t value;
};

// Speed.exe 1.4, 0x706918: text, kind (+0x20), value (+0x24). The US and the European program have the same rows.
constexpr std::array<CheatCode, CheatCodes::kCount> kCodes = {{
    {"119focus", CheatKind::Car, 1},
    {"893neon", CheatKind::Car, 3},
    {"899eclipse", CheatKind::Car, 7},
    {"371impreza", CheatKind::Car, 12},
    {"222lancer", CheatKind::Car, 13},
    {"922sentra", CheatKind::Car, 17},
    {"667tiburon", CheatKind::Car, 15},
    {"334mygolf", CheatKind::Car, 0},
    {"77peugeot", CheatKind::Car, 5},
    {"777rx7", CheatKind::Car, 8},
    {"350350z", CheatKind::Car, 16},
    {"111skyline", CheatKind::Car, 19},
    {"221miata", CheatKind::Car, 2},
    {"2000s2000", CheatKind::Car, 10},
    {"889civic", CheatKind::Car, 4},
    {"228supra", CheatKind::Car, 9},
    {"240240sx", CheatKind::Car, 18},
    {"342integra", CheatKind::Car, 14},
    {"239celica", CheatKind::Car, 6},
    {"973rsx777", CheatKind::Car, 11},
    {"allmylvloneparts", CheatKind::PerformanceLevel, 1},
    {"allmylvl2parts", CheatKind::PerformanceLevel, 2},
    {"seemylvl2parts", CheatKind::VisualLevel, 2},
    {"gimmesomecircuits", CheatKind::Tracks, 1},
    {"gimmesomesprints", CheatKind::Tracks, 4},
    {"gimmesomedrag", CheatKind::Tracks, 2},
    {"driftdriftbaby", CheatKind::Tracks, 8},
    {"slidingwithstyle", CheatKind::DriftPhysics, 0},
    {"givemenismo", CheatKind::ReadyMadeCar, string_hash("NISMO_PRESET")},
    {"gimmeppablo", CheatKind::ReadyMadeCar, string_hash("PETEY_PABLO")},
    {"gotcharobzombie", CheatKind::ReadyMadeCar, string_hash("ROBZOMBIE_PRESET")},
    {"havyamystikal", CheatKind::ReadyMadeCar, string_hash("MYSTIKAL_PRESET")},
    {"needmylostprophets", CheatKind::ReadyMadeCar, string_hash("LOSTPRO_PRESET")},
}};

bool is_active(const std::bitset<CheatCodes::kCount>& active, CheatKind kind, uint32_t value) {
    for (size_t i = 0; i < kCodes.size(); ++i)
        if (active[i] && kCodes[i].kind == kind && kCodes[i].value == value) return true;
    return false;
}

bool ends_with(std::string_view text, std::string_view end) {
    return text.size() >= end.size() && text.substr(text.size() - end.size()) == end;
}

}  // namespace

std::optional<std::string_view> CheatCodes::type(char c) {
    if (typed_.size() == kTypedCharacters) typed_.erase(0, 1);
    typed_.push_back(c);
    for (size_t i = 0; i < kCodes.size(); ++i) {
        if (!ends_with(typed_, kCodes[i].text)) continue;
        active_.set(i);
        // The only code that a second time switches off again (0x59e460).
        if (kCodes[i].kind == CheatKind::DriftPhysics) drift_physics_ = !drift_physics_;
        typed_.clear();
        return kCodes[i].text;
    }
    return std::nullopt;
}

bool CheatCodes::car(int type) const {
    return is_active(active_, CheatKind::Car, uint32_t(type));
}

bool CheatCodes::ready_made_car(uint32_t preset) const {
    return is_active(active_, CheatKind::ReadyMadeCar, preset);
}

bool CheatCodes::visual_level(int level) const {
    return is_active(active_, CheatKind::VisualLevel, uint32_t(level));
}

bool CheatCodes::performance_level(int level) const {
    return is_active(active_, CheatKind::PerformanceLevel, uint32_t(level));
}

// A track with several modes belongs to the first of circuit, drag, drift and sprint.
bool CheatCodes::track(uint32_t mode_mask) const {
    for (const uint32_t kind : {1u, 2u, 8u, 4u})
        if (mode_mask & kind) return is_active(active_, CheatKind::Tracks, kind);
    return false;
}

}  // namespace nfsu
