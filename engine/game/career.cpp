#include "game/career.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <sstream>

namespace nfsu {
namespace {
constexpr int kVersion = 1;
constexpr size_t kMaxOpen = 12;  // RefreshOpenEvents 0x5a2270: höchstens 12 Einträge auf der Karte

uint32_t checksum(const std::string& s) {  // FNV-1a, nur gegen kaputte oder angefangene Dateien
    uint32_t h = 2166136261u;
    for (unsigned char c : s) h = (h ^ c) * 16777619u;
    return h;
}
}  // namespace

Career::Career(std::vector<CareerEvent> events) : events_(std::move(events)) {}

void Career::new_game(const std::string& car, int difficulty) {
    std::fill(std::begin(status_), std::end(status_), uint8_t(0));
    open_.clear();
    cash_ = earned_ = spent_ = 0;
    car_ = car;
    set_difficulty(difficulty);
    active_ = true;
    // Überspring-Pfad: Event 0 direkt gewonnen (StartEvent setzt 3, WinEvent 2), sein Preisgeld kommt aufs Konto.
    start_event(0);
    win_event(0, difficulty_);
}

bool Career::prerequisites_done(const CareerEvent& e) const {
    // 0x5a0fc0: nie für Event 0, nie für Safety Races, nicht wenn das Event selbst schon gewonnen (2) oder 4 ist.
    if (e.id == 0 || e.kind == 8) return false;
    const EventStatus own = status(e.id);
    if (own == EventStatus::Won || own == EventStatus::Unknown4) return false;
    bool all = true, any = false;
    for (int16_t p : e.prerequisites) {
        const EventStatus s = p >= 0 ? status(uint32_t(p)) : EventStatus::Locked;
        const CareerEvent* pe = p >= 0 ? event(uint32_t(p)) : nullptr;
        // Junkman (2) und Samantha (3) zählen auch verloren (Status 4/5) als erledigt.
        const bool done = s == EventStatus::Won ||
                          ((s == EventStatus::Unknown4 || s == EventStatus::Lost) && pe && (pe->kind == 2 || pe->kind == 3));
        all = all && done;
        any = any || done;
    }
    return e.prerequisite_rule == 1 ? any : all;
}

void Career::refresh_open_events() {
    // OpenAvailableEvents 0x5a1100: faul, erst jedes "offen" zurück auf 0, dann neu öffnen.
    for (uint8_t& s : status_)
        if (s == uint8_t(EventStatus::Open)) s = uint8_t(EventStatus::Locked);
    for (const CareerEvent& e : events_)
        if (e.id < 256 && prerequisites_done(e)) status_[e.id] = uint8_t(EventStatus::Open);
    open_.clear();
    for (uint32_t id = 1; id < 256 && open_.size() < kMaxOpen; ++id)
        if (status_[id] == uint8_t(EventStatus::Open)) open_.push_back(id);
}

void Career::start_event(uint32_t id) {
    if (id < 256) status_[id] = uint8_t(EventStatus::Started);
}

void Career::win_event(uint32_t id, int difficulty) {
    if (id >= 256) return;
    status_[id] = uint8_t(EventStatus::Won);
    if (const CareerEvent* e = event(id)) {
        const float purse = e->purse[difficulty < 0 ? 0 : (difficulty > 2 ? 2 : difficulty)];
        cash_ += purse;  // WinEvent 0x5a0dc0: nur der Sieg zahlt, kein Geld für Platz 2 und 3
        earned_ += purse;
    }
}

void Career::quit_event(uint32_t id) {
    if (id < 256) status_[id] = uint8_t(EventStatus::Lost);
}

std::string Career::save() const {
    std::ostringstream body;
    body << "nfsu-career " << kVersion << "\n";
    body << "cash " << cash_ << "\nearned " << earned_ << "\nspent " << spent_ << "\n";
    body << "car " << car_ << "\ndifficulty " << difficulty_ << "\nstatus ";
    for (uint8_t s : status_) body << char('0' + s);
    body << "\n";
    const std::string text = body.str();
    char sum[32];
    std::snprintf(sum, sizeof(sum), "sum %08x\n", checksum(text));
    return text + sum;
}

bool Career::load(const std::string& text) {
    const size_t at = text.rfind("sum ");
    if (at == std::string::npos) return false;
    if (std::strtoul(text.c_str() + at + 4, nullptr, 16) != checksum(text.substr(0, at))) return false;
    std::istringstream in(text.substr(0, at));
    std::string key;
    int version = 0;
    if (!(in >> key >> version) || key != "nfsu-career" || version != kVersion) return false;
    float cash = 0, earned = 0, spent = 0;
    std::string car, status;
    int difficulty = 1;
    while (in >> key) {
        if (key == "cash") in >> cash;
        else if (key == "earned") in >> earned;
        else if (key == "spent") in >> spent;
        else if (key == "car") in >> car;
        else if (key == "difficulty") in >> difficulty;
        else if (key == "status") in >> status;
    }
    if (status.size() != 256 || car.empty()) return false;
    for (size_t i = 0; i < 256; ++i) {
        if (status[i] < '0' || status[i] > '5') return false;
        status_[i] = uint8_t(status[i] - '0');
    }
    cash_ = cash;
    earned_ = earned;
    spent_ = spent;
    car_ = car;
    set_difficulty(difficulty);
    active_ = true;
    open_.clear();
    return true;
}

int career_mode_to_race_mode(uint32_t m) {
    switch (m) {
        case 0: return 0;  // Circuit
        case 1: return 5;  // Drag
        case 2: return 1;  // Sprint
        case 3: return 6;  // Drift
        case 4: return 1;  // Time-Trial: Ersatz Sprint allein
        case 5: return 2;  // Lap Knock Out
        default: return 0;
    }
}

const char* career_mode_event_name(uint32_t m) {
    switch (m) {
        case 1: return "drag";
        case 2: return "sprint";
        case 3: return "drift";
        case 4: return "sprint";
        case 5: return "knockout";
        default: return "circuit";
    }
}

}  // namespace nfsu
