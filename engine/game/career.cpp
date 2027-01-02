#include "game/career.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <sstream>

#include "game/car_reputation.h"
#include "game/magazines.h"

namespace nfsu {
namespace {
constexpr int kVersion = 1;
constexpr int kFirstPerformanceRow = 16;  // rows of the price list from here on are performance parts
constexpr uint32_t kUniqueLevel = 4;
constexpr size_t kMaxOpen = 12;  // RefreshOpenEvents 0x5a2270: höchstens 12 Einträge auf der Karte

uint32_t checksum(const std::string& s) {  // FNV-1a, nur gegen kaputte oder angefangene Dateien
    uint32_t h = 2166136261u;
    for (unsigned char c : s) h = (h ^ c) * 16777619u;
    return h;
}

// ScaleCashEvent 0x5a1b10: purse and opponent skills follow the smallest open event of another kind.
void scale_cash_event(CareerEvent& cash, uint32_t progress) {
    if (progress == 0 || progress > 113) return;
    const int band = progress < 50 ? 0 : progress < 78 ? 1 : 2;
    static const float purse[3][3] = {{225, 300, 375}, {525, 700, 825}, {2250, 3000, 3750}};
    for (int d = 0; d < 3; ++d) cash.purse[d] = purse[band][d];
    // Skill of each opponent on easy, every difficulty adds one. One opponent breaks the rule: the second one of the
    // first band has 1, 3, 4.
    static const int easy_skill[3][3] = {{1, 2, 2}, {3, 2, 2}, {3, 3, 4}};
    for (size_t k = 0; k < cash.opponents.size() && k < 3; ++k)
        for (int d = 0; d < 3; ++d) cash.opponents[k].skill[d] = int16_t(easy_skill[band][k] + d);
    if (band == 0 && cash.opponents.size() > 1) cash.opponents[1].skill[0] = 1;
}

// "cover <slot> <variant> <masthead> <headline> <model> <background> <pose> <car or -> <parts>"
bool read_cover(std::istream& in, std::map<int, MagazineCover>& covers) {
    int slot = -1;
    MagazineCover c;
    CoverChoice& k = c.choice;
    std::string parts;
    if (!(in >> slot >> k.variant >> k.masthead >> k.headline >> k.model >> k.background >> k.pose >> c.car >> parts) ||
        !parse_part_list(parts, c.parts))
        return false;
    if (c.car == "-") c.car.clear();
    covers[slot] = std::move(c);
    return true;
}

}  // namespace

int upgrade_category(int path) {
    static const int kCategory[kUpgradePaths] = {16, 21, 18, 22, 24, 23, 19, 20, 17};  // 0x5a0350
    return path >= 0 && path < kUpgradePaths ? kCategory[path] : -1;
}

Career::Career(std::vector<CareerEvent> events, std::vector<UpgradePrice> prices)
    : events_(std::move(events)), prices_(std::move(prices)) {}

void Career::reset() {
    std::shared_ptr<const CarPartDatabase> parts = std::move(parts_);
    const CheatCodes cheats = cheats_;
    *this = Career(std::move(events_), std::move(prices_));
    parts_ = std::move(parts);
    cheats_ = cheats;
}

float Career::car_stars() const {
    return parts_ ? car_reputation(*parts_, prices_, garage_.career) : 0.0f;
}

void Career::begin_prolog(int difficulty) {
    std::fill(std::begin(status_), std::end(status_), uint8_t(0));
    open_.clear();
    cash_ = earned_ = spent_ = 0;
    bought_ = {};
    levels_ = {};
    junkman_ = {};
    turbo_brand_ = 0;
    garage_movie_seen_ = false;
    pending_reward_ = 0;
    news_ = {};
    garage_.new_career();
    magazines_ = announce_ = 0;
    cover_of_.clear();
    heard_.clear();
    car_.clear();
    set_difficulty(difficulty);
    active_ = true;
    start_event(0);
}

void Career::buy_car(const std::string& car, int car_price) {
    // Career::BuyCar 0x5a2540: Bargeld minus Preis, "ausgegeben" plus.
    car_ = car;
    cash_ -= float(car_price);
    spent_ += float(car_price);
}

void Career::trade_car(const std::string& car, int cost, CarPartChoices parts) {
    buy_car(car, cost);
    garage_.career = std::move(parts);
}

void Career::new_game(const std::string& car, int difficulty, int car_price) {
    // Überspring-Pfad: Event 0 direkt gewonnen (StartEvent setzt 3, WinEvent 2), sein Preisgeld kommt aufs Konto.
    begin_prolog(difficulty);
    win_event(0, difficulty_);
    buy_car(car, car_price);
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
        const bool done = s == EventStatus::Won || ((s == EventStatus::Unknown4 || s == EventStatus::Lost) && pe &&
                                                    (pe->kind == 2 || pe->kind == 3));
        all = all && done;
        any = any || done;
    }
    return e.prerequisite_rule == 1 ? any : all;
}

void Career::refresh_open_events() {
    // OpenAvailableEvents 0x5a1100: faul, erst jedes "offen" zurück auf 0, dann neu öffnen.
    for (uint8_t& s : status_)
        if (s == uint8_t(EventStatus::Open)) s = uint8_t(EventStatus::Locked);
    // Aufsteigend nach id und mit sofort geschriebenem Status wie 0x5a12b7..0x5a1332: ein verlorenes
    // Junkman-Event ist schon wieder "offen", wenn sein Nachfolger geprüft wird.
    for (uint32_t id = 0; id < 256; ++id) {
        const CareerEvent* e = event(id);
        if (e && prerequisites_done(*e)) status_[id] = uint8_t(EventStatus::Open);
    }
    if (stuck()) open_cash_event();
    open_.clear();
    for (uint32_t id = 1; id < 256 && open_.size() < kMaxOpen; ++id)
        if (status_[id] == uint8_t(EventStatus::Open)) open_.push_back(id);
}

int Career::url_rank(int category) const {
    int best = 100;  // Anfangswert 0x5a134e: nur ein Platz darunter zählt
    bool found = false;
    for (const CareerEvent& e : events_) {
        if (e.id >= 256 || e.kind != 6 || e.url_category != category || status(e.id) != EventStatus::Won) continue;
        if (e.url_rank < best) best = e.url_rank, found = true;
    }
    return found ? best : -1;
}

int Career::last_won_event() const {
    int last = -1;
    for (const CareerEvent& e : events_)
        if (e.id < 256 && e.kind != 8 && status(e.id) == EventStatus::Won && int(e.id) > last) last = int(e.id);
    return last == 0x71 ? 0x70 : last;  // 0x5a287e: das Finale nimmt die Zeile des Events davor
}

bool Career::unlocked(uint32_t kind, uint32_t value, uint32_t arg) const {
    if (finished()) return true;
    // Die Prüfer gehen die ids aufsteigend durch und entscheiden am ersten Treffer.
    for (uint32_t id = 0; id < 256; ++id) {
        const CareerEvent* e = event(id);
        if (!e) continue;
        for (const CareerReward& r : e->rewards)
            if (r.kind == kind && r.value == value && (kind == 2 || r.arg == arg))
                return status(id) == EventStatus::Won;
    }
    return true;
}

bool Career::car_unlocked(uint32_t car_hash) const {
    return unlocked(2, car_hash, 0);
}

bool Career::track_unlocked(int track, int direction) const {
    return unlocked(3, uint32_t(track), uint32_t(direction));
}

bool Career::upgrade_unlocked(int path, int level) const {
    const int category = upgrade_category(path);
    if (category < 0 || level < 0 || level > kUpgradeLevels) return false;
    return level == 0 || unlocked(0, uint32_t(category), uint32_t(level));
}

bool Career::upgrade_offered(int path, int level) const {
    return upgrade_unlocked(path, level) || (upgrade_category(path) >= 0 && cheats_.performance_level(level));
}

bool Career::upgrade_bought(int path, int level) const {
    if (path < 0 || path >= kUpgradePaths || level < 0 || level > kUpgradeLevels) return false;
    return level == 0 || (bought_[size_t(path)] & (1 << (level - 1))) != 0;
}

int Career::upgrade_price(int path, int level) const {
    const int category = upgrade_category(path);
    return category < 0 ? 0 : part_price(category, level);
}

bool Career::part_unlocked(int row, int level) const {
    return row < 0 || level <= 0 || unlocked(0, uint32_t(row), uint32_t(level));
}

bool Career::part_offered(int row, int level) const {
    return part_unlocked(row, level) || cheats_.visual_level(level);
}

int Career::new_part_level(int row) const {
    const CareerEvent* won = news_.event >= 0 ? event(uint32_t(news_.event)) : nullptr;
    if (!won || row < 0) return 0;
    for (const CareerReward& r : won->rewards) {
        const bool counts = row < kFirstPerformanceRow || r.arg != kUniqueLevel;
        if (counts && r.kind == 0 && r.value == uint32_t(row)) return int(r.arg);
    }
    return 0;
}

void Career::add_style_points(int points) {
    news_.style_from = style_points_;
    news_.reward_vinyl = false;
    style_points_ = std::max(style_points_ + points, 0);
}

bool Career::spend(int amount) {
    if (amount < 0 || cash_ < float(amount)) return false;  // CanPlayerPurchasePart 0x508510: Bargeld >= Preis
    cash_ -= float(amount);
    spent_ += float(amount);
    return true;
}

int Career::part_price(int category, int level) const {
    if (level < 1 || level > kUpgradeLevels) return 0;
    for (const UpgradePrice& p : prices_)
        if (int(p.category) == category) return p.price[level - 1];
    return 0;
}

Purchase Career::check_upgrade(int path, int level) const {
    if (!upgrade_offered(path, level)) return Purchase::Locked;
    if (upgrade_bought(path, level)) return Purchase::Installed;
    // CanPlayerPurchase 0x50ab90: cash >= price
    if (cash_ < float(upgrade_price(path, level))) return Purchase::NoMoney;
    // A level missing below the installed one comes only from a save of before NFS-6980. It can still be bought.
    return level > levels_[size_t(path)] + 1 ? Purchase::LevelMissing : Purchase::Bought;
}

Purchase Career::buy_upgrade(int path, int level, int brand) {
    const Purchase result = check_upgrade(path, level);
    if (result != Purchase::Bought && result != Purchase::Installed) return result;
    if (result == Purchase::Bought) {
        const float price = float(upgrade_price(path, level));
        cash_ -= price;
        spent_ += price;
        bought_[size_t(path)] = uint8_t(bought_[size_t(path)] | (1 << (level - 1)));
    }
    levels_[size_t(path)] = level;
    if (path == kTurboPath && level > 0 && (brand != 0 || result == Purchase::Bought)) turbo_brand_ = brand;
    return result;
}

bool Career::all_unlocked_upgrades_bought() const {
    for (int path = 0; path < kUpgradePaths; ++path)
        for (int level = 1; level <= kUpgradeLevels; ++level)
            if (upgrade_unlocked(path, level) && !upgrade_bought(path, level)) return false;
    return true;
}

bool Career::stuck() const {
    bool tournament = false;
    for (const CareerEvent& e : events_) {
        if (status(e.id) != EventStatus::Open || e.kind == 8) continue;
        if (e.kind != 1) return false;
        tournament = true;
    }
    if (!tournament) return false;
    float missing = 0;
    for (int path = 0; path < kUpgradePaths; ++path)
        for (int level = 1; level <= kUpgradeLevels; ++level)
            if (upgrade_unlocked(path, level) && !upgrade_bought(path, level))
                missing += float(upgrade_price(path, level));
    return missing > cash_;
}

void Career::open_cash_event() {
    // OpenNextCashEvent 0x5a1850: das erste Safety Race mit Status 0; ist keins mehr da, alle zurück auf 0.
    auto next = [&]() -> CareerEvent* {
        CareerEvent* best = nullptr;
        for (CareerEvent& e : events_)
            if (e.kind == 8 && status(e.id) == EventStatus::Locked && (!best || e.id < best->id)) best = &e;
        return best;
    };
    CareerEvent* cash = next();
    if (!cash) {
        for (const CareerEvent& e : events_)
            if (e.kind == 8 && e.id < 256) status_[e.id] = uint8_t(EventStatus::Locked);
        cash = next();
    }
    if (!cash || cash->id >= 256) return;
    status_[cash->id] = uint8_t(EventStatus::Open);
    uint32_t progress = 0;
    for (uint32_t id = 0; id < 256 && !progress; ++id)
        if (status(id) == EventStatus::Open && event(id) && event(id)->kind != 8) progress = id;
    scale_cash_event(*cash, progress);
}

EntryLock Career::entry_lock(uint32_t id) const {
    const CareerEvent* e = event(id);
    if (!e) return EntryLock::None;
    // 0x4c5f20: erlaubt ab Sterne >= Event +0x18.
    if (parts_ && float(e->required_stars) > car_stars()) return EntryLock::Stars;
    if (e->kind == 8) return EntryLock::None;
    // 0x4c5f80 prüft ein Merkerbyte des Briefings (Schreiber nicht gelesen); gefolgert: ein Safety Race ist offen.
    for (const CareerEvent& x : events_)
        if (x.kind == 8 && status(x.id) == EventStatus::Open) return EntryLock::SafetyRace;
    if (e->kind == 1 && !all_unlocked_upgrades_bought()) return EntryLock::Upgrades;
    return EntryLock::None;
}

int Career::buy_unlocked_upgrades() {
    int bought = 0;
    for (int path = 0; path < kUpgradePaths; ++path)
        for (int level = 1; level <= kUpgradeLevels; ++level)
            if (upgrade_unlocked(path, level) && !upgrade_bought(path, level)) {
                // An owned level below it that was taken off goes back in first.
                if (check_upgrade(path, level) == Purchase::LevelMissing && upgrade_bought(path, level - 1))
                    buy_upgrade(path, level - 1);
                bought += buy_upgrade(path, level) == Purchase::Bought;
            }
    return bought;
}

uint32_t Career::next_event() {
    refresh_open_events();
    for (uint32_t id : open_)
        if (const CareerEvent* e = event(id); e && e->kind == 8) return id;
    for (uint32_t id : open_) {
        if (entry_lock(id) == EntryLock::Upgrades) buy_unlocked_upgrades();
        if (entry_lock(id) == EntryLock::None) return id;
    }
    return 0;
}

void Career::start_event(uint32_t id) {
    if (id < 256) status_[id] = uint8_t(EventStatus::Started);
    news_ = {};
}

void Career::win_event(uint32_t id, int difficulty) {
    if (id >= 256) return;
    status_[id] = uint8_t(EventStatus::Won);
    news_.event = int(id);
    if (const CareerEvent* e = event(id)) {
        const float purse = e->purse[difficulty < 0 ? 0 : (difficulty > 2 ? 2 : difficulty)];
        cash_ += purse;  // WinEvent 0x5a0dc0: nur der Sieg zahlt, kein Geld für Platz 2 und 3
        earned_ += purse;
        for (const CareerReward& r : e->rewards) {
            const int slot = r.kind == 1 ? magazine_slot(r.value) : -1;
            grant_magazine(slot);
        }
    }
}

void Career::grant_magazine(int slot) {
    if (slot < 0 || slot >= kMagazineSlots || has_magazine(slot)) return;
    magazines_ |= 1u << slot;
    announce_ |= 1u << slot;
    magazine_cover(slot);
}

const MagazineCover* Career::magazine_cover(int slot) {
    if (!has_magazine(slot)) return nullptr;
    const auto found = cover_of_.find(slot);
    if (found != cover_of_.end()) return &found->second;
    if (!covers_ || size_t(slot) >= covers_->slots.size()) return nullptr;
    // ponytail: eigener Startwert aus dem Stand statt des globalen Zufalls 0x6f227c, den die Engine nicht führt.
    uint32_t rng = uint32_t(earned_) * 2654435761u + uint32_t(slot) + 1;
    const std::optional<CoverChoice> choice = choose_cover(*covers_, {covers_->slots[size_t(slot)].name}, rng);
    if (!choice) return nullptr;
    return &(cover_of_[slot] = MagazineCover{*choice, car_, garage_.career});
}

// MAGAZINE_TASK_n liegt auf Platz 10 + n. TASK_1..3: alle Leistungspfade mindestens auf Stufe n (0x51aed0, die
// Optik-Pfade 9 und 10 zählen nicht). TASK_4: ein Rufstern (0x51b382, Schwelle 1,0 aus 0x6cc7bc).
// TASK_5..8: Optikstufen 1 bis 4 (game/car_reputation.h).
void Career::award_task_magazines() {
    const int lowest = *std::min_element(levels_.begin(), levels_.begin() + kUpgradePaths);
    for (int level = 1; level <= lowest; ++level) grant_magazine(kMagazineRaceSlots - 1 + level);
    if (car_stars() >= 1.0f) grant_magazine(kMagazineRaceSlots - 1 + 4);
    const unsigned visual = parts_ ? visual_magazines(*parts_, garage_.career) : 0u;
    for (int level = 1; level <= 4; ++level)
        if (visual >> (level - 1) & 1u) grant_magazine(kMagazineRaceSlots - 1 + 4 + level);
    set_online_reputation(online_reputation_);  // a new career has lost them, the reputation has not
}

void Career::set_online_reputation(int points) {
    online_reputation_ = std::clamp(points, kLowestReputation, kHighestReputation);
    const int earned = reputation_magazines(online_reputation_);
    for (int level = 1; level <= earned; ++level) grant_magazine(kMagazineRaceSlots - 1 + 12 + level);
}

int Career::new_magazine() const {
    for (int slot = 0; slot < kMagazineSlots; ++slot)
        if ((announce_ >> slot) & 1u) return slot;
    return -1;
}

void Career::quit_event(uint32_t id) {
    if (id < 256) status_[id] = uint8_t(EventStatus::Lost);
}

std::string Career::save() const {
    std::ostringstream body;
    body << "nfsu-career " << kVersion << "\n";
    body << "cash " << cash_ << "\nearned " << earned_ << "\nspent " << spent_ << "\n";
    // Ohne begonnene Karriere gibt es nur die Autos aus CUSTOMIZE RIDE.
    if (!active_) body << "active 0\n";
    body << "car " << (car_.empty() ? "-" : car_) << "\ndifficulty " << difficulty_ << "\nbought ";
    for (uint8_t b : bought_) body << char('0' + b);
    body << "\nlevels ";
    for (int l : levels_) body << char('0' + l);
    body << "\nstatus ";
    for (uint8_t s : status_) body << char('0' + s);
    body << "\n" << garage_.save();
    // Missing in saves from before card NFS-5779.
    if (std::find(junkman_.begin(), junkman_.end(), true) != junkman_.end()) {
        body << "junkman ";
        for (const bool j : junkman_) body << (j ? '1' : '0');
        body << "\n";
    }
    if (turbo_brand_) body << "turbobrand " << turbo_brand_ << "\n";  // missing in saves before NFS-6962
    if (garage_movie_seen_) body << "garagemovie 1\n";
    if (pending_reward_) body << "reward " << pending_reward_ << "\n";
    if (news_.event >= 0 || news_.style_from >= 0 || news_.reward_vinyl)  // missing in saves before NFS-7652
        body << "news " << news_.event << " " << news_.style_from << " " << news_.reward_vinyl << "\n";
    if (style_points_) body << "style " << style_points_ << "\n";
    if (online_reputation_ != kLowestReputation) body << "onlinereputation " << online_reputation_ << "\n";
    if (magazines_) body << "magazines " << magazines_ << " " << announce_ << "\n";
    for (const auto& [slot, c] : cover_of_) {
        const CoverChoice& k = c.choice;
        body << "cover " << slot << " " << k.variant << " " << k.masthead << " " << k.headline << " " << k.model << " "
             << k.background << " " << k.pose << " " << (c.car.empty() ? "-" : c.car) << " " << part_list(c.parts)
             << "\n";
    }
    for (const std::string& key : heard_) body << "heard " << key << "\n";
    if (stats_.starts() > 0) stats_.write(body);
    records_.write(body);
    quick_race_.write(body);
    const std::string text = body.str();
    char sum[32];
    std::snprintf(sum, sizeof(sum), "sum %08x\n", checksum(text));
    return text + sum;
}

// A save as it was read, before it is checked and taken over.
struct Career::Saved {
    float cash = 0, earned = 0, spent = 0;
    std::string car, status, bought, levels;    // bought and levels are missing in saves of milestone 1
    int difficulty = 1, active = 1, style = 0;  // style is missing in saves before card 3555
    int online_reputation = kLowestReputation;  // missing in saves before NFS-6442
    std::string junkman;
    int garage_movie = 0;
    int turbo_brand = 0;  // missing in saves before NFS-6962
    uint32_t pending_reward = 0;
    UnlockNews news;
    Garage garage;
    RaceStats stats;  // missing in saves before card 3367
    uint32_t magazines = 0, announce = 0;
    std::map<int, MagazineCover> covers;
    std::set<std::string> heard;
    RaceRecords records;           // missing in saves before NFS-5780
    QuickRaceSettings quick_race;  // lines only for changed modes, missing in saves before NFS-6423
};

bool Career::load(const std::string& text) {
    const size_t at = text.rfind("sum ");
    if (at == std::string::npos) return false;
    if (std::strtoul(text.c_str() + at + 4, nullptr, 16) != checksum(text.substr(0, at))) return false;
    std::istringstream in(text.substr(0, at));
    std::string key;
    int version = 0;
    if (!(in >> key >> version) || key != "nfsu-career" || version != kVersion) return false;
    Saved saved;
    while (in >> key)
        if (!read_entry(key, in, saved)) return false;
    if (!fits(saved)) return false;
    // Trap: digits that do not fit stop the load halfway, the status of the events before them is taken already.
    for (size_t i = 0; i < 256; ++i) {
        if (saved.status[i] < '0' || saved.status[i] > '5') return false;
        status_[i] = uint8_t(saved.status[i] - '0');
    }
    take(saved);
    return true;
}

// One entry of a save after its key, false for a broken one. Unknown keys are skipped.
bool Career::read_entry(const std::string& key, std::istream& in, Saved& s) {
    bool known = false;
    if (!s.garage.load_line(key, in, known)) return false;
    if (known) return true;
    if (key == "active")
        in >> s.active;
    else if (key == "cash")
        in >> s.cash;
    else if (key == "earned")
        in >> s.earned;
    else if (key == "spent")
        in >> s.spent;
    else if (key == "car")
        in >> s.car;
    else if (key == "difficulty")
        in >> s.difficulty;
    else if (key == "status")
        in >> s.status;
    else if (key == "bought")
        in >> s.bought;
    else if (key == "levels")
        in >> s.levels;
    else if (key == "junkman")
        in >> s.junkman;
    else if (key == "turbobrand")
        in >> s.turbo_brand;
    else if (key == "garagemovie")
        in >> s.garage_movie;
    else if (key == "reward")
        in >> s.pending_reward;
    else if (key == "news")
        in >> s.news.event >> s.news.style_from >> s.news.reward_vinyl;
    else if (key == "style")
        in >> s.style;
    else if (key == "onlinereputation")
        in >> s.online_reputation;
    else if (key == "magazines")
        in >> s.magazines >> s.announce;
    else if (key == "cover")
        return read_cover(in, s.covers);
    else if (key == "heard") {
        std::string line;
        if (in >> line) s.heard.insert(line);
    } else if (key == "stats")
        s.stats.read(in);
    else if (key == "record")
        return s.records.read(in);
    else if (key == "quickrace")
        return s.quick_race.read(in);
    return true;
}

// The strings of digits other than the status: the length of their table and only digits that exist.
bool Career::fits(const Saved& s) const {
    if (s.status.size() != 256 || s.car.empty()) return false;
    if (!s.bought.empty() && s.bought.size() != bought_.size()) return false;
    if (!s.levels.empty() && s.levels.size() != levels_.size()) return false;
    if (!s.junkman.empty() &&
        (s.junkman.size() != junkman_.size() || s.junkman.find_first_not_of("01") != std::string::npos))
        return false;
    for (char c : s.bought)
        if (c < '0' || c > '7') return false;
    for (char c : s.levels)
        if (c < '0' || c > '3') return false;
    return true;
}

void Career::take(Saved& s) {
    bought_ = {};
    levels_ = {};
    for (size_t i = 0; i < std::min(s.bought.size(), bought_.size()); ++i) bought_[i] = uint8_t(s.bought[i] - '0');
    for (size_t i = 0; i < std::min(s.levels.size(), levels_.size()); ++i) levels_[i] = s.levels[i] - '0';
    junkman_ = {};
    for (size_t i = 0; i < std::min(s.junkman.size(), junkman_.size()); ++i) junkman_[i] = s.junkman[i] == '1';
    turbo_brand_ = s.turbo_brand;
    garage_movie_seen_ = s.garage_movie != 0;
    pending_reward_ = s.pending_reward;
    news_ = s.news;
    cash_ = s.cash;
    earned_ = s.earned;
    spent_ = s.spent;
    car_ = s.car == "-" ? std::string() : s.car;  // save() writes "-" for "no car yet"
    set_difficulty(s.difficulty);
    active_ = s.active != 0;
    if (!active_) car_.clear();
    garage_ = std::move(s.garage);
    style_points_ = s.style > 0 ? s.style : 0;
    online_reputation_ = std::clamp(s.online_reputation, kLowestReputation, kHighestReputation);
    stats_ = s.stats;
    magazines_ = s.magazines;
    announce_ = s.announce & s.magazines;
    cover_of_ = std::move(s.covers);
    heard_ = std::move(s.heard);
    records_ = std::move(s.records);
    quick_race_ = s.quick_race;
    open_.clear();
}

int career_mode_to_race_mode(uint32_t m) {
    switch (m) {
        case 0:
            return 0;  // Circuit
        case 1:
            return 5;  // Drag
        case 2:
            return 1;  // Sprint
        case 3:
            return 6;  // Drift
        case 4:
            return 1;  // Time-Trial: Ersatz Sprint allein
        case 5:
            return 2;  // Lap Knock Out
        default:
            return 0;
    }
}

const char* career_mode_event_name(uint32_t m) {
    switch (m) {
        case 1:
            return "drag";
        case 2:
            return "sprint";
        case 3:
            return "drift";
        case 4:
            return "sprint";
        case 5:
            return "knockout";
        default:
            return "circuit";
    }
}

}  // namespace nfsu
