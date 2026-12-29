// Belohnungen, Leistungsteile, Sperren und Safety Races der Karriere (game/career.h) und die Bildschirme dazu
// (CUSTOMIZE, Sperrmeldung im Briefing, gesperrte Autos und Strecken im Schnellrennen).
#include <set>
#include <string>

#include "assets/car_parts.h"
#include "assets/car_presets.h"
#include "assets/chunk.h"
#include "check.h"
#include "core/file.h"
#include "frontend/feng_hash.h"
#include "frontend/feng_renderer.h"
#include "frontend/front_end_flow.h"
#include "frontend/language.h"
#include "game/career.h"
#include "game/career_race.h"
#include "game/magazines.h"

using namespace nfsu;
using namespace nfsu::frontend;
using nfsu::test::check;

namespace {

Career load_career(const std::string& game_dir) {
    const ChunkFile frontb = ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"));
    return Career(load_career_events(frontb), load_upgrade_prices(frontb));
}

void win(Career& c, uint32_t from, uint32_t to) {
    for (uint32_t id = from; id <= to; ++id) c.start_event(id), c.win_event(id, c.difficulty());
}

bool only_prolog_forces_a_car(const Career& c) {
    for (const CareerEvent& e : c.events())
        if (e.id != 0 && e.forced_car != 0) return false;
    return c.event(0)->forced_car != 0;
}

// Im Hauptmenü bis CUSTOMIZE RIDE blättern und bestätigen.
bool customize_ride(FrontEndFlow& flow) {
    flow.update(3000);
    for (int i = 0; i < 8; ++i) {
        const int focus = flow.player().focus();
        if (focus >= 0 && flow.player().package().objects[size_t(focus)].hash == feng_hash("Customize")) {
            flow.press(MenuKey::Accept);
            flow.update(3000);
            return true;
        }
        flow.press(MenuKey::Down);
    }
    return false;
}

}  // namespace

NFSU_TEST_DATA(career_rewards_and_unlocks) {
    Career c = load_career(game_dir);
    std::set<uint32_t> cars;
    for (const CarTypeInfo& t : load_car_types(ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN"))))
        if (!t.is_traffic()) cars.insert(t.hash());
    int car_rewards = 0, unknown = 0;
    for (const CareerEvent& e : c.events())
        for (const CareerReward& r : e.rewards)
            if (r.kind == 2) ++car_rewards, unknown += !cars.count(r.value);
    check(car_rewards == 20 && unknown == 0, "20 Auto-Belohnungen, alle sind CarTypeInfo-Hashes");

    c.new_game("MIATA", 1, 9500);
    check(c.cash() == 500 && c.spent() == 9500, "Startauto bezahlt: 10000 - 9500 (CarTypeInfo +0xc7c)");
    check(c.car_unlocked(string_hash("MIATA")) && !c.car_unlocked(string_hash("FOCUS")) &&
              !c.car_unlocked(string_hash("SKYLINE")),
          "nach Event 0 ist die MIATA frei, FOCUS und SKYLINE nicht");
    check(c.track_unlocked(1003, 0) && !c.track_unlocked(1301, 0), "Strecke 1003 frei, 1301 erst nach Event 3");
    win(c, 3, 3);
    check(c.track_unlocked(1301, 0), "Event 3 schaltet 1301 frei");

    // Leistungsteile: Event 6 gibt Motor, Getriebe und Reifen Stufe 1 frei.
    check(c.upgrade_price(2, 1) == 500 && c.upgrade_price(2, 3) == 2000 && c.upgrade_price(3, 2) == 2000,
          "Preise aus 0x34a01");
    check(!c.upgrade_unlocked(2, 1) && c.upgrade_unlocked(2, 0) && c.buy_upgrade(2, 1) == Purchase::Locked,
          "vor Event 6 gesperrt");
    check(c.all_unlocked_upgrades_bought(), "nichts frei: nichts fehlt");
    win(c, 6, 6);
    check(c.upgrade_unlocked(2, 1) && c.upgrade_unlocked(6, 1) && c.upgrade_unlocked(7, 1) &&
              !c.upgrade_unlocked(3, 1) && !c.upgrade_unlocked(2, 2),
          "nach Event 6: Motor, Getriebe, Reifen Stufe 1");
    check(!c.all_unlocked_upgrades_bought(), "drei Teile fehlen");
    const float before = c.cash();
    check(c.buy_upgrade(2, 1) == Purchase::Bought && c.cash() == before - 500 && c.levels()[2] == 1, "Motor 1 gekauft");
    check(c.buy_upgrade(2, 1) == Purchase::Installed && c.cash() == before - 500, "zweimal kaufen kostet nichts");
    check(
        c.buy_upgrade(2, 0) == Purchase::Installed && c.levels()[2] == 0 && c.buy_upgrade(2, 1) == Purchase::Installed,
        "Serie und zurück");

    Career d = load_career(game_dir);
    check(d.load(c.save()) && d.cash() == c.cash() && d.levels() == c.levels() && d.upgrade_bought(2, 1) &&
              !d.upgrade_bought(6, 1),
          "Spielstand behält gekaufte und eingebaute Teile");
    Career e = load_career(game_dir);
    e.new_game("MIATA", 1, 0);
    std::string old = e.save();
    // Stand ohne die Zeilen "bought" und "levels" wie aus Meilenstein 1, Prüfsumme neu.
    for (const char* key : {"bought ", "levels "}) {
        const size_t a = old.find(key), b = old.find('\n', a);
        old.erase(a, b - a + 1);
    }
    old.erase(old.rfind("sum "));
    uint32_t h = 2166136261u;
    for (unsigned char ch : old) h = (h ^ ch) * 16777619u;
    char sum[16];
    std::snprintf(sum, sizeof(sum), "sum %08x\n", h);
    Career f = load_career(game_dir);
    check(f.load(old + sum) && f.active() && f.levels()[2] == 0, "Spielstand ohne Teile lädt weiter");
}

NFSU_TEST_DATA(career_locks_and_safety_race) {
    Career c = load_career(game_dir);
    c.new_game("MIATA", 1, 9500);
    win(c, 1, 8);
    c.refresh_open_events();
    check(c.status(9) == EventStatus::Open && c.entry_lock(9) == EntryLock::Upgrades,
          "Drag-Turnier 9 offen, aber Teile fehlen");
    check(c.buy_upgrade(2, 1) == Purchase::Bought && c.buy_upgrade(6, 1) == Purchase::Bought &&
              c.buy_upgrade(7, 1) == Purchase::Bought && c.entry_lock(9) == EntryLock::None,
          "nach drei Käufen frei");

    // Pleite vor einem Turnier: nichts außer dem Turnier offen, Teile teurer als das Bargeld.
    Career p = load_career(game_dir);
    p.new_game("MIATA", 1, 9500);
    win(p, 1, 8);
    std::string text = p.save();
    const size_t at = text.find("cash ");
    text.replace(at, text.find('\n', at) - at, "cash 100");
    text.erase(text.rfind("sum "));
    uint32_t h = 2166136261u;
    for (unsigned char ch : text) h = (h ^ ch) * 16777619u;
    char sum[16];
    std::snprintf(sum, sizeof(sum), "sum %08x\n", h);
    check(p.load(text + sum), "Stand mit 100 Bargeld");
    p.refresh_open_events();
    check(p.stuck() && p.status(120) == EventStatus::Open && p.entry_lock(9) == EntryLock::SafetyRace &&
              p.entry_lock(120) == EntryLock::None,
          "Safety Race 120 offen, Turnier gesperrt");
    check(p.event(120)->purse[0] == 225 && p.event(120)->purse[1] == 300 && p.event(120)->purse[2] == 375,
          "Preisgeld nach Fortschritt (ids unter 50)");
    int races = 0;
    while (p.stuck() && races < 20) {
        const uint32_t id = p.open_events().back();
        p.start_event(id);
        p.win_event(id, 1);
        p.refresh_open_events();
        ++races;
    }
    // 1500 für drei Teile, 100 vorhanden, 300 je Rennen: 5 Rennen (120, 121, 122, dann wieder 120, 121).
    check(races == 5 && !p.stuck() && p.cash() == 1600 && p.entry_lock(9) == EntryLock::Upgrades,
          "Safety Races wiederholen sich, bis das Geld reicht: " + std::to_string(races));
}

// From QUICK RACE in the main menu: locked cars and tracks do not lead on, open ones start the race.
static void check_quick_race_locks(FrontEndFlow& flow, const Career& c) {
    flow.press(MenuKey::Accept);
    flow.press(MenuKey::Accept);  // erster Modus (Circuit)
    flow.update(500);
    check(flow.screen() == Screen::CarSelect, "Autowahl");
    bool focus = false;
    for (int i = 0; i < 40; ++i) flow.press(MenuKey::Right), focus = focus || flow.car() == "FOCUS";
    check(!focus, "the locked FOCUS is not in the list");
    for (int i = 0; i < 40 && flow.car() != "MIATA"; ++i) flow.press(MenuKey::Left);
    flow.press(MenuKey::Accept);
    flow.update(500);
    check(flow.screen() == Screen::TrackSelect, "Streckenwahl");
    for (int i = 0; i < 20 && c.track_unlocked(flow.track_id(), 0); ++i) flow.press(MenuKey::Right);
    flow.press(MenuKey::Accept);
    check(flow.screen() == Screen::TrackSelect,
          "gesperrte Strecke " + std::to_string(flow.track_id()) + " führt nicht weiter");
    for (int i = 0; i < 20 && (flow.track_id() != 1003 || flow.reverse()); ++i) flow.press(MenuKey::Left);
    flow.press(MenuKey::Accept);
    check(flow.screen() == Screen::RaceOptions, "Rennoptionen");
    flow.press(MenuKey::Accept);
    check(flow.take_race_request().has_value(), "die MIATA fährt");
}

NFSU_TEST_DATA(career_shop_and_dialog_screens) {
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    Career c = load_career(game_dir);
    flow.set_career(&c);
    flow.set_skip_prolog(true);  // GO UNDERGROUND ohne Prolog (Entwicklerschalter des Originals)
    flow.update(3000);
    flow.press(MenuKey::Up);  // GO UNDERGROUND
    flow.press(MenuKey::Accept);
    flow.update(3000);
    check(flow.screen() == Screen::UgMenu && c.cash() == 500, "neue Karriere: 500 Bargeld");
    check(flow.take_save_request(), "gespeichert");
    {
        const int cash = flow.player().package().find_object(feng_hash("cashola"));
        const std::u16string shown = cash < 0 ? std::u16string()
                                              : object_text(flow.player().package().objects[size_t(cash)],
                                                            flow.player().state(size_t(cash)), &flow.language());
        check(shown == u"Bank: $$500", "Bargeld im Knotenpunkt: \"Bank: %s\" mit doppeltem Dollarzeichen");
    }

    auto object = [&](const char* name) { return flow.player().package().find_object(feng_hash(name)); };
    auto text = [&](const std::string& name) {
        const int o = flow.player().package().find_object(feng_hash(name));
        return o < 0 ? std::u16string()
                     : object_text(flow.player().package().objects[size_t(o)], flow.player().state(size_t(o)),
                                   &flow.language());
    };
    // Knotenpunkt: von RACE MAP zu CUSTOMIZE.
    for (int i = 0; i < 6 && flow.player().focus() != object("CUSTOMIZE"); ++i) flow.press(MenuKey::Down);
    check(flow.player().focus() == object("CUSTOMIZE"), "CUSTOMIZE wählbar");
    flow.press(MenuKey::Accept);
    flow.update(500);
    check(flow.screen() == Screen::Garage, "CUSTOMIZE: Garage");
    flow.press(MenuKey::Right);
    flow.press(MenuKey::Accept);
    flow.update(500);
    check(flow.screen() == Screen::UgShop, "Performance: Leistungsteile");
    flow.press(MenuKey::Right);
    check(text("PerfStatsTitle").find(u"LOCKED") != std::u16string::npos, "Motor Stufe 1 gesperrt");
    win(c, 6, 6);
    flow.press(MenuKey::Left);
    flow.press(MenuKey::Right);
    check(text("PerfStatsTitle").find(u"$$500") != std::u16string::npos, "nach Event 6: Preis 500");
    flow.press(MenuKey::Accept);
    check(flow.screen() == Screen::UgBrand && c.levels()[2] == 0, "the brands come first");
    flow.press(MenuKey::Accept);
    flow.press(MenuKey::Accept);  // OK to "Buy this part?"
    check(c.levels()[2] == 1 && c.cash() > 0 && text("PerfStatsTitle").find(u"INSTALLED") != std::u16string::npos,
          "gekauft und eingebaut");
    flow.press(MenuKey::Back);
    check(flow.screen() == Screen::Garage && flow.take_save_request(), "zurück: gespeichert");
    flow.press(MenuKey::Back);
    check(flow.screen() == Screen::UgMenu, "und zum Knotenpunkt");

    // Schnellrennen: FOCUS ist erst nach Event 8 frei.
    flow.press(MenuKey::Back);
    flow.update(3000);
    flow.press(MenuKey::Down);  // von UndergroundMode auf QuickRace
    flow.press(MenuKey::Up);
    for (int i = 0; i < 8 && flow.player().focus() != object("QuickRace"); ++i) flow.press(MenuKey::Down);
    check_quick_race_locks(flow, c);

    // Sperrmeldung im Briefing: Turnier 9 ohne die freien Teile.
    FrontEndFlow lock = FrontEndFlow::load(game_dir);
    Career t = load_career(game_dir);
    t.new_game("MIATA", 1, 9500);
    win(t, 1, 8);
    lock.set_career(&t);
    lock.open_underground_menu();
    lock.update(3000);
    lock.press(MenuKey::Accept);  // RACE MAP
    for (int i = 0; i < 12 && lock.map_event() != 9; ++i) lock.press(MenuKey::Right);
    check(lock.screen() == Screen::UgMap && lock.map_event() == 9, "Karte: Event 9");
    lock.press(MenuKey::Accept);
    lock.update(3000);
    lock.press(MenuKey::Accept);  // MEDIUM
    const PackagePlayer* dialog = lock.dialog();
    check(dialog && !lock.take_career_start(), "Sperrmeldung statt Start");
    if (dialog) {
        const int m = dialog->package().find_object(feng_hash("message_blurb"));
        check(m >= 0 && dialog->state(size_t(m)).label_hash == 0xc00999e5, "Meldung: alle Leistungsteile kaufen");
    }
    lock.press(MenuKey::Accept);
    check(!lock.dialog() && lock.screen() == Screen::UgBriefing, "Meldung geschlossen, Briefing bleibt");
}

// Knotenpunkt: Knöpfe ohne Ziel sind abgeschaltet, nach dem Finale auch Karte, Speichern und CUSTOMIZE.
NFSU_TEST_DATA(career_hub_buttons) {
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    Career c = load_career(game_dir);
    c.new_game("MIATA", 1, 9500);
    flow.set_career(&c);
    flow.open_underground_menu();
    flow.update(3000);
    auto object = [&](const char* name) { return flow.player().package().find_object(feng_hash(name)); };
    auto enabled = [&](const char* name) {
        for (int b : flow.player().buttons())
            if (b == object(name)) return true;
        return false;
    };
    check(enabled("MapScreen") && enabled("SAVE") && enabled("CUSTOMIZE"), "RACE MAP, SAVE und CUSTOMIZE wählbar");
    check(enabled("UGRanking") && enabled("STATISTICS"), "RANKINGS und STATISTICS wählbar");
    check(enabled("Magazines"), "MAGAZINES wählbar");
    for (int i = 0; i < 6; ++i) {
        flow.press(MenuKey::Down);
        const int focus = flow.player().focus();
        if (focus != object("MapScreen") && focus != object("SAVE") && focus != object("CUSTOMIZE") &&
            focus != object("UGRanking") && focus != object("STATISTICS") && focus != object("Magazines"))
            check(false, "Fokus auf einem Knopf ohne Ziel");
    }

    // Briefing: Auftraggeber mit Porträt (Event 1: Jose).
    flow.open_underground_menu();
    flow.press(MenuKey::Accept);
    flow.press(MenuKey::Accept);
    flow.update(500);
    const int portrait = object("Heads"), name = object("CharacterName");
    check(flow.screen() == Screen::UgBriefing && portrait >= 0 && name >= 0, "Briefing von Event 1");
    if (portrait >= 0 && name >= 0)
        check(flow.player().state(size_t(portrait)).texture_hash == c.event(1)->host &&
                  flow.player().state(size_t(name)).text == u"Jose",
              "Porträt und Name des Auftraggebers");

    for (uint32_t id = 1; id <= 113; ++id)
        if (c.event(id)) c.start_event(id), c.win_event(id, 1);
    while (c.new_magazine() >= 0) c.magazine_shown(c.new_magazine());  // Magazinbildschirme kämen sonst zuerst
    flow.open_underground_menu();
    flow.update(500);
    check(c.finished() && !enabled("MapScreen") && !enabled("SAVE") && !enabled("CUSTOMIZE"),
          "nach dem Finale alles gesperrt");
    check(flow.dialog() != nullptr, "Glückwunschmeldung");
    flow.press(MenuKey::Accept);
    check(!flow.dialog() && flow.screen() == Screen::UgRank, "nach der Meldung die Rangliste (MU_UG_RankScreen)");
    flow.press(MenuKey::Back);
    check(flow.screen() == Screen::UgMenu && !flow.dialog(),
          "zurück in den Knotenpunkt, die Meldung kommt nicht noch einmal");
    flow.press(MenuKey::Accept);
    check(flow.screen() == Screen::UgRank, "RANKINGS im Knotenpunkt");
    flow.press(MenuKey::Back);
    flow.press(MenuKey::Back);
    check(flow.screen() == Screen::MainMenu, "zurück ins Hauptmenü");
}

// Prolog: Willkommenstext, Event 0 mit erzwungenem Auto, danach die Autowahl (MU_UG_ChooseCareerCar).
NFSU_TEST_DATA(career_prolog) {
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    Career c = load_career(game_dir);
    flow.set_career(&c);
    flow.update(3000);
    flow.press(MenuKey::Up);  // GO UNDERGROUND
    flow.press(MenuKey::Accept);
    flow.press(MenuKey::Accept);  // Willkommenstext
    check(c.active() && c.car().empty() && c.status(0) == EventStatus::Started,
          "Prolog: Karriere ohne Auto, Event 0 läuft");
    const auto start = flow.take_career_start();
    check(start && start->event_id == 0 && start->difficulty == 1, "Prolog: Event 0 wird gestartet");

    const ChunkFile frontb = ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"));
    const std::vector<CarPreset> presets = load_car_presets(frontb);
    const std::vector<CareerEntrant> field = career_entrants(*c.event(0), c.car(), presets, "Ich");
    check(!field.front().car.empty() && field.front().preset == c.event(0)->forced_car && field.size() > 1,
          "Prolog: das Spielerauto kommt aus dem Preset des Events");

    // Verloren: zurück ins Hauptmenü, nichts gekauft.
    Career lost = c;
    lost.quit_event(0);
    flow.set_career(&lost);
    flow.open_underground_menu();
    check(flow.screen() == Screen::MainMenu, "Prolog verloren: Hauptmenü");
    check(only_prolog_forces_a_car(c), "nur Event 0 gibt das Spielerauto vor");
    check(customize_ride(flow) && flow.screen() == Screen::RideSelect, "CUSTOMIZE RIDE auch ohne Karriereauto");
    flow.press(MenuKey::Accept);
    check(flow.screen() == Screen::Garage, "CUSTOMIZE RIDE öffnet die Garage");

    flow.set_career(&c);
    c.win_event(0, 1);
    Career reloaded = load_career(game_dir);
    check(reloaded.load(c.save()) && reloaded.needs_first_car(), "Speichern und Laden ohne erstes Auto");
    flow.open_underground_menu();
    flow.update(3000);
    check(flow.screen() == Screen::UgChooseCar, "Prolog gewonnen: Autowahl");
    const std::string first = flow.car();
    flow.press(MenuKey::Right);
    flow.press(MenuKey::Left);
    check(flow.car() == first, "Pfeiltasten wechseln das Auto und kommen zurück");
    flow.press(MenuKey::Back);
    check(flow.screen() == Screen::UgChooseCar, "ohne Auto kein Zurück");
    const float cash = c.cash();
    flow.press(MenuKey::Accept);
    check(flow.screen() == Screen::UgMenu && c.car() == flow.car() && c.cash() < cash && flow.take_save_request(),
          "Accept bucht das Auto und führt in den Knotenpunkt");
}

// Willkommenstext: Exit führt zurück, ohne eine Karriere anzulegen.
NFSU_TEST_DATA(career_welcome_screen) {
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    Career c = load_career(game_dir);
    flow.set_career(&c);
    flow.update(3000);
    flow.press(MenuKey::Up);  // GO UNDERGROUND
    flow.press(MenuKey::Accept);
    flow.update(3000);
    check(flow.screen() == Screen::UgExplained && !c.active(), "ohne Karriere zuerst der Willkommenstext");
    flow.press(MenuKey::Back);
    check(flow.screen() == Screen::MainMenu && !c.active() && !flow.take_save_request(),
          "Exit: zurück, keine Karriere");
}

NFSU_TEST_DATA(career_magazines) {
    Career c = load_career(game_dir);
    std::set<int> slots;
    for (const CareerEvent& e : c.events())
        for (const CareerReward& r : e.rewards)
            if (r.kind == 1) slots.insert(magazine_slot(r.value));
    check(slots.size() == 11 && *slots.begin() == 0 && *slots.rbegin() == 10,
          "die 11 Magazin-Belohnungen der Events sind die Plätze 0..10");

    c.new_game("MIATA", 1, 9500);
    check(c.new_magazine() == -1, "neue Karriere ohne Magazin");
    c.start_event(19), c.win_event(19, 1);
    const int slot = c.new_magazine();
    check(slot >= 0 && c.has_magazine(slot), "der Sieg in Event 19 bringt ein Magazin");
    Career loaded = load_career(game_dir);
    check(loaded.load(c.save()) && loaded.has_magazine(slot) && loaded.new_magazine() == slot,
          "Magazin und Ankündigung stehen im Spielstand");
    loaded.magazine_shown(slot);
    check(loaded.new_magazine() == -1 && loaded.has_magazine(slot), "gezeigt heißt nicht verloren");

    for (uint32_t id = 1; id <= 113; ++id)
        if (c.event(id)) c.start_event(id), c.win_event(id, 1);
    c.award_task_magazines();
    check(!c.has_magazine(11), "ohne Leistungsteile kein Aufgaben-Magazin");
    c.buy_unlocked_upgrades();
    c.award_task_magazines();
    check(c.has_magazine(11) && c.has_magazine(12) && c.has_magazine(13),
          "alle Leistungsteile bringen die Magazine der Stufen 1 bis 3");

    const LanguageTable english = LanguageTable::load(ChunkFile::load(path_join(game_dir, "Languages/English.bin")));
    std::set<std::u16string> blurbs;
    for (int i = 0; i < kMagazineSlots; ++i) {
        const std::u16string* name = english.find(magazine_name_key(i));
        const std::u16string* blurb = english.find(magazine_blurb_key(i));
        check(name != nullptr && blurb != nullptr, "jeder Platz hat Name und Kurztext");
        if (blurb) blurbs.insert(*blurb);
    }
    check(blurbs.size() == 27, "27 verschiedene Kurztexte");
    check(to_utf8(*english.find(magazine_name_key(2))) == "Chrom & Flammen", "Platz 2 wie im Original");
}

// Streckenrekorde (TASK_9..12) gegen die echte Streckentabelle. Der Kurztext des Platzes nennt die Rennart.
NFSU_TEST_DATA(record_magazines) {
    const LanguageTable english = LanguageTable::load(ChunkFile::load(path_join(game_dir, "Languages/English.bin")));
    const auto tracks = load_track_infos(ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN")));
    const auto record = [&](int id, int direction, double lap, int points = 0, int laps = 1, int difficulty = 2) {
        const nfsu::TrackInfo* t = find_track(tracks, id);
        RaceRecordInput race;
        race.reverse = direction != 0;
        race.difficulty = difficulty;
        race.best_lap = lap;
        race.drift_points = points;
        race.laps = laps;
        return t ? record_magazine_slot(*t, race) : -2;
    };
    const char* kinds[] = {"drag", "circuit", "drift", "sprint"};
    for (int k = 0; k < 4; ++k)
        check(to_utf8(*english.find(magazine_blurb_key(19 + k))).find(kinds[k]) != std::string::npos,
              std::string("Platz ") + std::to_string(19 + k) + " ist der Rekord " + kinds[k]);
    check(record(1201, 0, 25.9) == 19 && record(1201, 1, 25.9) == -1, "Drag-Rekord je Richtung");
    check(record(1001, 0, 78.0) == 20 && record(1001, 1, 78.0) == -1, "Rundkurs: beste Runde");
    check(record(1102, 0, 71.0) == 22, "Sprint-Rekord auf jeder Sprintstrecke");
    check(record(1301, 0, 0, 50294, 2) == 21 && record(1301, 0, 0, 50293, 2) == -1,
          "Drift: Punkte je Runde über einem Viertel des Rekords");
    check(record(1201, 0, 25.9, 0, 1, 1) == -1 && record(1201, 0, 0) == -1, "nur schwer und mit Runde");
}

NFSU_TEST_DATA(career_magazine_popup) {
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    Career c = load_career(game_dir);
    c.new_game("MIATA", 1, 9500);
    c.start_event(19), c.win_event(19, 1);
    flow.set_career(&c);
    flow.open_underground_menu();
    flow.update(500);
    check(flow.screen() == Screen::UgMagazine, "vor dem Knotenpunkt erscheint das gewonnene Magazin");
    if (flow.screen() != Screen::UgMagazine) return;
    const PackagePlayer* popup = &flow.player();
    for (const char* n : {"MagazineName", "MagazineBlurb", "MagazineCover"})
        check(popup->package().find_object(feng_hash(n)) >= 0, std::string("MU_UG_MagazineGiveth hat ") + n);
    flow.take_save_request();
    flow.press(MenuKey::Accept);
    check(flow.screen() == Screen::UgMenu && c.new_magazine() == -1 && flow.take_save_request(),
          "OK schließt, merkt und speichert");
    flow.open_underground_menu();
    check(flow.screen() == Screen::UgMenu, "dasselbe Magazin kommt nicht zweimal");
}
