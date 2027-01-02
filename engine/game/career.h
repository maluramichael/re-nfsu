#pragma once
// Karriere ("GO UNDERGROUND"): Status je Event, Freischaltung, Geld, Spielstand. Reine Logik ohne Grafik.
// Regeln nach dem Original, am Dekompilat des Caliko06-Klons (Commit 78f6fc3) gelesen; Einzelheiten in
// docs/race/karriere.md Abschnitt "Karriere":
//   Career::ArePrerequisitesDone 0x5a0fc0, OpenAvailableEvents 0x5a1100, RefreshOpenEvents 0x5a2270,
//   StartEvent 0x5a0ce0, WinEvent 0x5a0dc0. Prüfstein: die Siegfolge des Orakels (census/career_oracle.json).
//
// Karte 3367: ohne Prolog und Filme; neue Karriere wie der Überspring-Pfad des Originals (Event 0 gilt als
// gewonnen, festes Startauto). Leistungsteile, Freischaltungen, Turniersperre und Safety Races nach
// IsUpgradeUnlocked 0x5a1550, IsCarUnlocked 0x5a1630, IsTrackUnlocked 0x5a16f0,
// AreAllUnlockedPhysicsUpgradesPurchased 0x5a1fa0, IsPlayerStuck 0x5a2040, OpenNextCashEvent 0x5a1850,
// ScaleCashEvent 0x5a1b10. Rufsterne der Turniere (+0x18) nach 0x4c5f20 und game/car_reputation.h; sie brauchen die
// Teile-Datenbank (set_part_database).
#include <array>
#include <cstdint>
#include <iosfwd>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "assets/car_parts.h"
#include "assets/track_data.h"
#include "game/car_customization.h"
#include "game/cheat_codes.h"
#include "game/magazine_cover.h"
#include "game/online_reputation.h"
#include "game/quick_race.h"
#include "game/race_records.h"
#include "game/race_stats.h"

namespace nfsu {

enum class EventStatus : uint8_t { Locked = 0, Open = 1, Won = 2, Started = 3, Unknown4 = 4, Lost = 5 };

// Pfade der Leistungsteile in der Reihenfolge von UpgradeSpec: 0 Gewicht, 1 Fahrwerk, 2 Motor, 3 Turbo, 4 Nitro,
// 5 ECU, 6 Getriebe, 7 Reifen, 8 Bremsen (9, 10 sind Optikteile und zählen hier nicht, 0x5a1fa0 überspringt sie).
constexpr int kUpgradePaths = 9;
constexpr int kTurboPath = 3;
constexpr int kEnginePath = 2;
constexpr int kBrakePath = 8;
constexpr int kUpgradeLevels = 3;
// Startauto einer neuen Karriere: CarTypeInfo-Index 2 (Überspring-Pfad 0x4b3513: Career::BuyCar(2)).
constexpr int kCareerStartCar = 2;
// Pfad -> Kategorie der Preisliste und der Belohnungen (0x5a0350), -1 für andere Pfade.
int upgrade_category(int path);

enum class Purchase { Bought, Installed, Locked, NoMoney, LevelMissing };
// Sperre im Briefing (0x4c60a1..0x4c6175), in dieser Reihenfolge geprüft: Stars = dem Karriereauto fehlen Rufsterne,
// Safety = erst ein Safety Race fahren, Upgrades = Turnier erst mit allen freien Leistungsteilen.
enum class EntryLock { None, Stars, SafetyRace, Upgrades };

// The movie of these events plays when the map picks them, before the briefing; the start after it shows none
// (Speed.exe 1.4, 0x4c4ee0). All others play theirs after the briefing (0x4c5e43).
inline bool movie_before_briefing(uint32_t event) {
    return event == 7 || event == 15 || event == 92;
}

// The movie between the briefing and the race, empty for those the map has shown already.
inline std::string movie_before_race(const CareerEvent& event) {
    return movie_before_briefing(event.id) ? std::string() : event.movie_before;
}

// What the last race has unlocked, for the mark in the garage ([0x760270] to [0x760288] in Speed.exe 1.4). The start of
// the next career race forgets all of it (0x5a0ce0).
struct UnlockNews {
    int event = -1;             // won event, its rewards are new (0x5a3f00)
    int style_from = -1;        // style points before the last booking: what they reached since is new (0x49e9d0)
    bool reward_vinyl = false;  // a unique vinyl taken as a reward (0x4c87ac)
};

class Career {
public:
    explicit Career(std::vector<CareerEvent> events, std::vector<UpgradePrice> prices = {});

    // Neue Karriere über den Überspring-Pfad: alles zurück, Event 0 gewonnen (sein Preisgeld auf dem Konto),
    // Karriereauto car zum Preis car_price. Startauto des Originals ist CarTypeInfo-Index 2 (MIATA).
    void new_game(const std::string& car, int difficulty = 1, int car_price = 0);
    // Neue Karriere wie im Original (0x5a0a00, StartEvent 0 0x5a0ce0): alles zurück, Event 0 gestartet, noch kein Auto.
    // Nach dem Prolog-Sieg wählt der Spieler sein Auto (MU_UG_ChooseCareerCar), buy_car bucht es.
    void begin_prolog(int difficulty = 1);
    void buy_car(const std::string& car, int car_price);
    // Another career car with its parts (0x4c3730): cash minus cost, "spent" plus cost, both also for a negative cost
    // (money back). The performance parts stay. Rules and price: game/car_trade.h.
    void trade_car(const std::string& car, int cost, CarPartChoices parts);
    // Event 0 gewonnen, aber das erste Auto noch nicht gewählt.
    bool needs_first_car() const { return active_ && car_.empty() && status(0) == EventStatus::Won; }
    // Zustand wie direkt nach dem Anlegen: keine Karriere, keine Autos aus CUSTOMIZE RIDE (Profilwechsel). Events und
    // Preise bleiben.
    void reset();

    bool prerequisites_done(const CareerEvent& e) const;
    // Karte aufbauen: erst alle "offen" zurück, dann alles mit erfüllten Voraussetzungen öffnen; Liste der offenen
    // ids > 0, aufsteigend, höchstens 12.
    void refresh_open_events();
    const std::vector<uint32_t>& open_events() const { return open_; }

    void start_event(uint32_t id);
    void win_event(uint32_t id, int difficulty);  // Status 2, Bargeld und "verdient" += Preisgeld[Schwierigkeit]
    void quit_event(uint32_t id);                 // verloren oder abgebrochen: Status 5

    EventStatus status(uint32_t id) const { return id < 256 ? EventStatus(status_[id]) : EventStatus::Locked; }
    const CareerEvent* event(uint32_t id) const { return find_career_event(events_, id); }
    const std::vector<CareerEvent>& events() const { return events_; }
    bool active() const { return active_; }
    // Leistungsteile: Stufe 0 ist immer frei und im Besitz; jede Stufe 1..3 wird einzeln gekauft.
    bool upgrade_unlocked(int path, int level) const;
    // For sale in the shop: unlocked or opened by a cheat code (0x509d70). The rules of the career go by
    // upgrade_unlocked, a code does not lock a tournament (0x5a1fa0).
    bool upgrade_offered(int path, int level) const;
    bool upgrade_bought(int path, int level) const;
    int upgrade_price(int path, int level) const;
    // What buy_upgrade would answer, without buying. A new level needs the one below it installed, owned is not enough
    // (0x50aac0). Without the money it says NoMoney first, as the original does (0x50b2d0).
    Purchase check_upgrade(int path, int level) const;
    // Kaufen und einbauen; eine schon gekaufte Stufe wird nur eingebaut (0x5a25a0, 0x5047d0). brand: what the brand
    // page was on, 0 = nobody chose. Fitting a bought level again goes over that page too and takes its brand
    // (0x50b3cc).
    Purchase buy_upgrade(int path, int level, int brand = 0);
    // Brand of the turbo that was fitted last (NN of the language text BRAND_NN), for its sound only. 0 = none chosen:
    // no turbo yet, or a save from before NFS-6962. Taking the turbo off keeps it, as in the original (0x50b4d8).
    int turbo_brand() const { return turbo_brand_; }
    // Eingebaute Stufen für UpgradeSpec::level.
    const std::array<int, 11>& levels() const { return levels_; }
    bool all_unlocked_upgrades_bought() const;  // 0x5a1fa0
    // Unique parts from the Junkman, one flag per path (UpgradeSpec::junkman, [0x75f1f4 + path * 4] in Speed.exe). They
    // come on top of the installed level and stay.
    const std::array<bool, 11>& junkman() const { return junkman_; }
    void take_junkman(int path) {
        if (path >= 0 && path < kUpgradePaths) junkman_[size_t(path)] = true;
    }
    // Every performance part bought and installed, locked or not (teleporter "Everything").
    void install_all_upgrades() {
        for (int path = 0; path < kUpgradePaths; ++path) take_junkman(path);
        bought_.fill(uint8_t((1 << kUpgradeLevels) - 1));
        for (int path = 0; path < kUpgradePaths; ++path) levels_[size_t(path)] = kUpgradeLevels;
    }
    // 0x5a2040: kein offenes Event außer Turnieren, und die fehlenden Teile sind teurer als das Bargeld.
    bool stuck() const;
    EntryLock entry_lock(uint32_t id) const;
    // Teile-Datenbank für die Rufsterne des Karriereautos. Ohne sie (Tests der übrigen Regeln) sperrt kein Event
    // wegen Sternen. reset() behält sie.
    void set_part_database(std::shared_ptr<const CarPartDatabase> parts) { parts_ = std::move(parts); }
    float car_stars() const;  // 0 ohne Datenbank
    const std::vector<UpgradePrice>& prices() const { return prices_; }
    // Kauft alle freien, fehlenden Leistungsteile, soweit das Geld reicht; liefert die Zahl der gekauften.
    int buy_unlocked_upgrades();
    // Nächstes Event beim Durchspielen ohne Menü (Tests): Karte neu aufbauen; ein offenes Safety
    // Race zuerst (wie der Cursor der Karte), sonst das kleinste offene ohne Sperre. Fehlen einem Turnier nur Teile,
    // werden sie gekauft. 0 = nichts mehr fahrbar.
    uint32_t next_event();

    // Freischaltungen: frei, wenn kein Event die Sache als Belohnung nennt, sonst wenn das erste solche Event
    // gewonnen ist (nach dem Finale ist alles frei).
    bool car_unlocked(uint32_t car_hash) const;           // car_hash = bStringHash des CarTypeInfo-Namens
    bool track_unlocked(int track, int direction) const;  // direction 0 vorwärts, 1 rückwärts (vermutet)

    // Optikteile (game/parts_shop.h): Preis und Sperre je Zeile der Preisliste (0x5a08f0, 0x5a1550), Bezahlen wie
    // BuyPart 0x5a2620. Zeile -1 ist kostenlos und frei.
    int part_price(int row, int level) const;
    bool part_unlocked(int row, int level) const;
    bool part_offered(int row, int level) const;  // or opened by a cheat code
    bool spend(int amount);                       // false: nicht genug Bargeld
    const UnlockNews& news() const { return news_; }
    void mark_reward_vinyl() { news_.reward_vinyl = true; }
    // Level that the last won event has unlocked in a row of the price list, 0 = none (0x5a4420). Unique performance
    // parts do not count (0x5a3f46).
    int new_part_level(int row) const;
    Garage& garage() { return garage_; }
    const Garage& garage() const { return garage_; }

    // Magazine (game/magazines.h): ein Sieg trägt die Magazin-Belohnung des Events ein (WinEvent 0x5a0dc0,
    // 0x5a0b40). new_magazine liefert den nächsten noch nicht gezeigten Platz, -1 wenn keiner wartet.
    bool has_magazine(int slot) const { return slot >= 0 && slot < 32 && (magazines_ >> slot) & 1u; }
    int new_magazine() const;
    // Magazine für Aufgaben, die der Stand jetzt erfüllt (Leistungsteile, erster Rufstern).
    void award_task_magazines();
    void grant_magazine(int slot);  // nur beim ersten Mal, dann angekündigt
    void set_cover_data(std::shared_ptr<const MagazineCoverData> covers) { covers_ = std::move(covers); }
    // Titelseite eines gewonnenen Magazins mit dem Auto von damals; nullptr ohne Magazin oder Daten. Fehlt sie
    // (Stand von früher), wird sie jetzt gewählt und festgehalten.
    const MagazineCover* magazine_cover(int slot);
    void magazine_shown(int slot) {
        if (slot >= 0 && slot < 32) announce_ &= ~(1u << slot);
    }

    // Won event whose unique part is still to be chosen, 0 = none. Saved, so that closing the game on the reward screen
    // does not cost the part (our own: the original keeps it only in memory).
    uint32_t pending_reward() const { return pending_reward_; }
    void set_pending_reward(uint32_t event_id) { pending_reward_ = event_id; }

    // The movie before the first visit of the garage, once per career ([0x76026f], hub 0x4eb05e).
    bool garage_movie_seen() const { return garage_movie_seen_; }
    void mark_garage_movie_seen() { garage_movie_seen_ = true; }

    // Speech lines that are spoken only once per career, [0x76029c] in Speed.exe. key has no blanks.
    bool speech_heard(const std::string& key) const { return heard_.count(key) != 0; }
    void mark_speech_heard(const std::string& key) { heard_.insert(key); }

    // Style-Punkte (Profil +0x210, Ghidra 0x758ad4): schalten Vinyls frei (assets/style_rewards.h). Die Rennen
    // vergeben sie (game/style_points.h), verbucht wird nach den Ergebnisseiten, auch im Schnellrennen.
    int style_points() const { return style_points_; }
    // Statistik des Profils (game/race_stats.h), für MU_UG_StatsScreen.
    const RaceStats& stats() const { return stats_; }
    RaceStats& stats() { return stats_; }
    // Best times of the profile (game/race_records.h); a new career keeps them.
    const RaceRecords& records() const { return records_; }
    RaceRecords& records() { return records_; }
    // Options of the quick race per mode, as the records part of the profile and not of the career.
    const QuickRaceSettings& quick_race() const { return quick_race_; }
    QuickRaceSettings& quick_race() { return quick_race_; }
    void add_style_points(int points);
    // Not part of a career or a profile and not saved: they hold until the program ends.
    const CheatCodes& cheats() const { return cheats_; }
    CheatCodes& cheats() { return cheats_; }

    // Online reputation (game/online_reputation.h). Setting it also gives the magazines it has earned. Not part of a
    // career: a new one keeps it, but wins the magazines again.
    int online_reputation() const { return online_reputation_; }
    void set_online_reputation(int points);

    float spent() const { return spent_; }
    float cash() const { return cash_; }
    float earned() const { return earned_; }
    const std::string& car() const { return car_; }
    int difficulty() const { return difficulty_; }
    void set_difficulty(int d) { difficulty_ = d < 0 ? 0 : (d > 2 ? 2 : d); }
    bool finished() const { return status(113) == EventStatus::Won; }  // Finale "Legend of the Street"
    // Rangliste "Underground Rankings": bester Platz der Kategorie (0..3) unter den gewonnenen Events der Art 6, -1
    // ohne Sieg (Career::GetUrlRank 0x5a1340).
    int url_rank(int category) const;
    // Höchste id eines gewonnenen Events, das kein Safety Race ist, höchstens 0x70; -1 ohne Sieg
    // (Career::GetLastWonEventTextRow 0x5a2690, wählt die Zeile der Fahrertabelle).
    int last_won_event() const;

    // Spielstand als Text mit Version und Prüfsumme. load: false bei falscher Version oder Prüfsumme (Stand bleibt).
    std::string save() const;
    bool load(const std::string& text);

private:
    struct Saved;  // career.cpp
    static bool read_entry(const std::string& key, std::istream& in, Saved& s);
    bool fits(const Saved& s) const;
    void take(Saved& s);
    bool unlocked(uint32_t kind, uint32_t value, uint32_t arg) const;
    void open_cash_event();

    std::vector<CareerEvent> events_;
    std::vector<UpgradePrice> prices_;
    std::shared_ptr<const CarPartDatabase> parts_;
    std::array<uint8_t, kUpgradePaths> bought_{};  // Bit l-1: Stufe l gekauft
    std::array<int, 11> levels_{};
    std::array<bool, 11> junkman_{};
    int turbo_brand_ = 0;
    bool garage_movie_seen_ = false;
    uint32_t pending_reward_ = 0;
    UnlockNews news_;
    uint8_t status_[256] = {};
    std::vector<uint32_t> open_;
    bool active_ = false;
    float cash_ = 0, earned_ = 0, spent_ = 0;
    std::string car_;
    int difficulty_ = 1;
    int style_points_ = 0;
    int online_reputation_ = kLowestReputation;
    uint32_t magazines_ = 0, announce_ = 0;  // ein Bit je Platz
    std::shared_ptr<const MagazineCoverData> covers_;
    std::map<int, MagazineCover> cover_of_;  // je Platz
    std::set<std::string> heard_;
    RaceStats stats_;
    RaceRecords records_;
    QuickRaceSettings quick_race_;
    CheatCodes cheats_;
    Garage garage_;
};

// Karriere-Rennart (+0x08) in die Rennart der Engine (RaceMode wie Quick Race): Circuit 0 -> 0, Drag 1 -> 5,
// Sprint 2 -> 1, Drift 3 -> 6, Time-Trial 4 -> Sprint 1 (Ersatz, allein gegen das Zeitlimit), Knockout 5 -> 2.
// Tabelle Career::StartRaceFromEvent 0x4b5df0 gegen frontend/track_table.h.
int career_mode_to_race_mode(uint32_t career_mode);
// Name der Rennart für -event / ModeRequest::event.
const char* career_mode_event_name(uint32_t career_mode);

}  // namespace nfsu
