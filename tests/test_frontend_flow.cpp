// Menüablauf und Skriptwiedergabe ohne Grafik, dazu (nur mit NFSU_FRONTEND_SHOT=<ordner>) Bilder der
// drei Menüs über ein echtes Fenster mit D3D9-Gerät.
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>

#include "assets/chunk.h"
#include "assets/texture_pack.h"
#include "audio/song_titles.h"
#include "check.h"
#include "core/file.h"
#include "frontend/career_map.h"
#include "frontend/feng_hash.h"
#include "frontend/feng_text.h"
#include "frontend/front_end.h"
#include "frontend/front_end_flow.h"
#include "game/career.h"
#include "gfx/device.h"
#include "hud/hud.h"
#include "platform/window.h"

using namespace nfsu;
using namespace nfsu::frontend;
using nfsu::test::check;

namespace {
float alpha_of(const PackagePlayer& p, int object) {
    return float(p.state(object).data.i(data_offset::Color + 3));
}
std::string name_of(const PackagePlayer& p, int object) {
    return object >= 0 ? p.package().objects[object].name : std::string("(keiner)");
}
}  // namespace

NFSU_TEST_DATA(frontend_scripts) {
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    const PackagePlayer& p = flow.player();
    const int qr = p.package().find_object(0xde511657);
    const int stats = p.package().find_object(0xf20e404a);
    check(qr >= 0 && stats >= 0, "MU_Main_PC: QuickRace und STATISTICS da");
    if (qr < 0 || stats < 0) return;
    // Init blendet die Knopftexte in 1400 ms ein (Alpha 455 - 455 = 0 am Anfang, 455 - 200 = 255 am Ende).
    check(alpha_of(p, stats) == 0,
          "STATISTICS am Anfang unsichtbar (Alpha " + std::to_string(alpha_of(p, stats)) + ")");
    flow.update(1400);
    flow.update(1600);  // the light starts when Init has ended
    check(alpha_of(p, stats) == 255, "STATISTICS nach 3 s sichtbar (Alpha " + std::to_string(alpha_of(p, stats)) + ")");
    // Fokus auf QuickRace: dessen HighLight-Skript schickt 0xabc08912 an hightlight02, dessen Gruppe wird sichtbar.
    check(p.focus() == qr, "Fokus startet auf QuickRace (Caliko06 frontend_menu.md)");
    const int bar = p.package().find_guid(0xd30ee);
    check(bar >= 0 && alpha_of(p, bar) == 255, "hightlight02 nach HighLight sichtbar (Alpha " +
                                                   (bar >= 0 ? std::to_string(alpha_of(p, bar)) : std::string("?")) +
                                                   ")");
    const int other_bar = p.package().find_guid(0xd324e);  // hightlight06 gehört zu STATISTICS
    check(other_bar >= 0 && alpha_of(p, other_bar) == 0, "hightlight06 bleibt unsichtbar");
    // MenuScreen fährt per Init-Skript an seine Endlage (Grundwert, letzte Abweichung 0).
    const int screen = p.package().find_object(feng_hash("MenuScreen"));
    const WorldTransform w = p.world(screen);
    check(std::fabs(w.origin_x + 5.6f) < 0.01f && std::fabs(w.origin_y + 111.155f) < 0.01f,
          "MenuScreen nach Init bei (-5.6, -111.155)");
}

// The chosen button fades in together with the others and lights up after that, as in the original (response kind 0x301
// at 0x4f1040, highlight after the Init script at 0x4b3304).
NFSU_TEST_DATA(frontend_highlight_after_intro) {
    const auto white = [](const PackagePlayer& p, int o) {
        return p.state(size_t(o)).data.i(data_offset::Color) == 242;
    };
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    const PackagePlayer& p = flow.player();
    const int quick = p.package().find_object(0xde511657), stats = p.package().find_object(0xf20e404a);
    const int bar = p.package().find_guid(0xd30ee);
    check(p.focus() == quick && alpha_of(p, quick) == 0 && alpha_of(p, bar) == 0, "QUICK RACE starts invisible");
    flow.update(1360);
    check(alpha_of(p, quick) == alpha_of(p, stats) && !white(p, quick), "all buttons fade in together");
    flow.update(40);
    check(alpha_of(p, quick) == 255 && white(p, quick) && !white(p, stats), "then QUICK RACE lights up");
    flow.press(MenuKey::Down);
    check(white(p, stats) && !white(p, quick), "the arrow key moves the light");

    flow.press(MenuKey::Back);
    const PackagePlayer* question = flow.dialog();
    check(question != nullptr, "question of the main menu");
    if (!question) return;
    const int yes = find_named(*question, "button1"), no = find_named(*question, "button2");
    check(question->focus() == no && alpha_of(*question, no) == 0, "Cancel starts invisible");
    flow.update(650);
    check(alpha_of(*question, no) == alpha_of(*question, yes) && alpha_of(*question, no) > 0,
          "OK and Cancel fade in together");
    flow.press(MenuKey::Left);  // still fading in: the light goes to the button chosen by then
    flow.update(50);
    flow.update(20);
    check(white(*question, yes) && !white(*question, no), "then the chosen button lights up");
    const int yes_bar = question->package().find_guid(0x7732), no_bar = question->package().find_guid(0xc0e3);
    flow.press(MenuKey::Right);
    flow.update(200);
    check(alpha_of(*question, no_bar) == 255 && alpha_of(*question, yes_bar) == 0, "only the bar of Cancel is lit");
    flow.press(MenuKey::Left);
    flow.update(200);
    check(alpha_of(*question, yes_bar) == 255 && alpha_of(*question, no_bar) == 0, "only the bar of OK is lit");

    FrontEndFlow early = FrontEndFlow::load(game_dir);
    early.press(MenuKey::Down);
    early.update(1400);
    check(white(early.player(), stats) && !white(early.player(), quick), "a key during the fade moves the light too");
}

// Die Ringe neben dem Logo drehen sich nur: die Rotation bleibt in jedem Augenblick eine Drehung (Länge 1), sie
// werden weder größer noch schief.
NFSU_TEST_DATA(frontend_rotation_tracks) {
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    const PackagePlayer& p = flow.player();
    int rings = 0;
    for (size_t i = 0; i < p.object_count(); ++i)
        if (p.package().objects[i].name.rfind("circle", 0) == 0) ++rings;
    check(rings == 4, "MU_Main_PC hat vier Ringe (" + std::to_string(rings) + ")");
    float worst = 0, quarter = 0;
    for (int step = 1; step <= 48; ++step) {
        flow.update(75);
        for (size_t i = 0; i < p.object_count(); ++i) {
            const FengObject& o = p.package().objects[i];
            if (o.name.rfind("circle", 0) != 0) continue;
            const WorldTransform w = p.world(int(i));
            const float sx = std::hypot(w.axis_x[0], w.axis_x[1]), sy = std::hypot(w.axis_y[0], w.axis_y[1]);
            worst = std::max(worst, std::max(std::fabs(sx - 1), std::fabs(sy - 1)));
            // circle(60): nach 450 ms von 1800 ms eine Vierteldrehung (0 -> 900 ms ist eine halbe).
            if (o.name == "circle(60)" && step == 6) quarter = std::fabs(w.axis_x[1]);
        }
    }
    check(worst < 0.001f, "Ringe behalten ihre Größe (Abweichung " + std::to_string(worst) + ")");
    check(quarter > 0.999f, "circle(60) steht nach 450 ms um 90 Grad gedreht (" + std::to_string(quarter) + ")");
}

NFSU_TEST_DATA(frontend_navigation) {
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.update(3000);
    const PackagePlayer* p = &flow.player();
    // Knöpfe von oben nach unten: GO UNDERGROUND -141, QUICK RACE -99, STATISTICS -58, CUSTOMIZE -16, ...
    flow.press(MenuKey::Down);
    check(name_of(*p, p->focus()) == "STATISTICS", "Pfeil runter: QuickRace -> " + name_of(*p, p->focus()));
    flow.press(MenuKey::Up);
    flow.press(MenuKey::Up);
    check(name_of(*p, p->focus()) == "UndergroundMode", "zweimal hoch: -> " + name_of(*p, p->focus()));
    flow.press(MenuKey::Up);
    check(name_of(*p, p->focus()) == "Online", "oben weiter: springt ans Ende -> " + name_of(*p, p->focus()));
    flow.press(MenuKey::Down);
    flow.press(MenuKey::Down);
    check(name_of(*p, p->focus()) == "QuickRace", "zurück auf QuickRace");

    flow.press(MenuKey::Accept);
    flow.update(16);
    check(flow.screen() == FrontEndFlow::Screen::ModeSelect, "Enter auf QUICK RACE: Modusauswahl");
    p = &flow.player();
    check(name_of(*p, p->focus()) == "Mode_1", "Modusauswahl: Fokus auf Mode_1");
    const int m1 = p->package().find_object(feng_hash("Mode_1"));
    check(m1 >= 0 && p->state(m1).label_hash == 0xd14b7fcd, "Mode_1 zeigt QUICKRACE_MODE_CIRCUIT");
    const int m7 = p->package().find_object(feng_hash("Mode_7"));
    check(m7 >= 0 && p->state(m7).visible && p->state(m7).label_hash == 0xc9794da1, "Mode_7 is SPLIT-SCREEN");
    flow.press(MenuKey::Down);
    check(name_of(*p, p->focus()) == "Mode_2", "Pfeil runter: Mode_2 (Sprint)");
    flow.press(MenuKey::Back);
    check(flow.screen() == FrontEndFlow::Screen::MainMenu, "Rücktaste: zurück ins Hauptmenü");
    flow.press(MenuKey::Accept);
    flow.press(MenuKey::Accept);  // Circuit
    check(!flow.take_race_request() && flow.screen() == FrontEndFlow::Screen::CarSelect && !flow.car().empty(),
          "Enter auf CIRCUIT: Autowahl mit " + flow.car());
    // Autowahl: rechts nächstes Auto, C Tuning, dort Motor (erste Zeile, Pfad 2) auf Stufe 2, Rücktaste zurück.
    const std::string first = flow.car();
    flow.press(MenuKey::Right);
    check(flow.car() != first, "Pfeil rechts: " + first + " -> " + flow.car());
    flow.press(MenuKey::Customize);
    flow.press(MenuKey::Right);
    flow.press(MenuKey::Right);
    for (int i = 0; i < 3; ++i) flow.press(MenuKey::Accept);  // level, brand, question
    check(flow.screen() == FrontEndFlow::Screen::Tuning && flow.levels()[2] == 2, "Tuning: Motor Stufe 2");
    flow.press(MenuKey::Back);
    flow.press(MenuKey::Accept);
    check(flow.screen() == FrontEndFlow::Screen::TrackSelect && flow.mode() == RaceMode::Circuit,
          "Enter: Streckenwahl im Modus Circuit");
    const std::vector<TrackEntry>& tracks = flow.track_entries();
    check(tracks.size() == 16 && flow.track_id() == 1003 && !flow.reverse(),
          "Circuit: 8 Strecken in zwei Richtungen, erste 1003 (" + std::to_string(tracks.size()) + ")");
    flow.press(MenuKey::Left);
    check(flow.track_id() == 1003, "die Liste läuft nicht um");
    flow.press(MenuKey::Right);
    check(flow.track_id() == 1005, "Pfeil rechts: Strecke 1005");
    flow.press(MenuKey::Accept);
    check(flow.screen() == FrontEndFlow::Screen::RaceOptions && !flow.take_race_request(), "Enter: Rennoptionen");
    flow.press(MenuKey::Accept);
    const auto r = flow.take_race_request();
    check(r && r->mode == RaceMode::Circuit && r->track_id == 1005 && r->car == flow.car() && r->upgrades.level[2] == 2,
          "Enter: RaceRequest Circuit 1005 mit Auto und Motor Stufe 2");
    check(!flow.take_race_request(), "Rennwunsch wird nur einmal geliefert");
}

// Einblendung des Lieds (frontend/song_chyron) auf Chyron.fng: Texte aus der Liedtabelle, nach 6,2 s weg.
NFSU_TEST_DATA(frontend_song_chyron) {
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    check(!flow.chyron(), "ohne Lied keine Einblendung");
    flow.show_song(
        {widen(audio::song_info(1).title), widen(audio::song_info(1).artist), widen(audio::song_info(1).album), {}});
    const PackagePlayer* chyron = flow.chyron();
    check(chyron != nullptr, "Chyron.fng aus GLOBALB.BUN");
    if (!chyron) return;
    const auto text = [&](const char* name) {
        const int o = chyron->package().find_object(feng_hash(name));
        return o < 0 ? std::string("(fehlt)") : to_utf8(chyron->state(size_t(o)).text);
    };
    check(text("TrackTitle") == "\"Born Too Slow\"" && text("ArtistName") == "The Crystal Method" &&
              text("AlbumTitle") == "Legion of Boom",
          "texts: " + text("TrackTitle") + " / " + text("ArtistName") + " / " + text("AlbumTitle"));
    flow.update(5000);
    check(flow.chyron() != nullptr, "nach 5 s noch da");
    flow.update(500);
    check(flow.chyron() != nullptr, "blendet aus");
    flow.update(800);
    check(!flow.chyron(), "nach 6,2 s weg");
}

// Bilder der Liedeinblendung über dem Hauptmenü und über der Rennanzeige. Nur mit NFSU_FRONTEND_SHOT=<ordner>.
NFSU_TEST_DATA(frontend_chyron_screenshot) {
    const char* dir = std::getenv("NFSU_FRONTEND_SHOT");
    if (!dir || !*dir) return;
    Window window("nfsu chyron test", 1024, 768);
    Device device(window.handle(), window.width(), window.height());
    FrontEnd menu(device.get(), game_dir);
    menu.show_song({audio::song_info(1).title, audio::song_info(1).artist, audio::song_info(1).album, {}});
    for (int i = 0; i < 120; ++i) {
        window.pump_messages();
        menu.update(1.0f / 60);
        if (device.begin_frame(0xff000000)) {
            menu.draw(full_screen(device.width(), device.height()));
            device.end_frame();
        }
    }
    check(device.save_screenshot(path_join(dir, "frontend_chyron.bmp")), "Bild frontend_chyron.bmp");
    hud::Hud race(device.get(), game_dir, 1001);
    race.show_song({audio::song_info(0).title, audio::song_info(0).artist, audio::song_info(0).album, {}});
    for (int i = 0; i < 120; ++i) {
        window.pump_messages();
        race.update(hud::HudState{}, 1.0f / 60);
        if (device.begin_frame(0xff000000)) {
            race.draw(full_screen(device.width(), device.height()));
            device.end_frame();
        }
    }
    check(device.save_screenshot(path_join(dir, "race_chyron.bmp")), "Bild race_chyron.bmp");
}

// Bilder der Menüs für Belege. Nur mit NFSU_FRONTEND_SHOT=<ordner>, öffnet ein Fenster.
NFSU_TEST(frontend_screenshots) {
    const char* dir = std::getenv("NFSU_FRONTEND_SHOT");
    if (!dir || !*dir) return;
    Window window("nfsu frontend test", 1024, 768);
    Device device(window.handle(), window.width(), window.height());
    FrontEnd menu(device.get(), game_dir);
    auto run = [&](float seconds, const char* file) {
        // NOLINTNEXTLINE(clang-analyzer-security.FloatLoopCounter): Zeitschritte im Test
        for (float t = 0; t < seconds; t += 1.0f / 60) {
            window.pump_messages();
            menu.update(1.0f / 60);
            if (device.begin_frame(0xff000000)) {
                menu.draw(full_screen(device.width(), device.height()));
                device.end_frame();
            }
        }
        if (file) {
            const bool ok = device.save_screenshot(path_join(dir, file));
            check(ok, std::string("Bild ") + file);
        }
    };
    run(3, "frontend_main.bmp");
    menu.press(MenuKey::Down);
    run(1, "frontend_main_statistics.bmp");
    menu.press(MenuKey::Up);
    menu.press(MenuKey::Accept);
    run(3, "frontend_mode.bmp");
    menu.press(MenuKey::Accept);
    run(3, "frontend_track.bmp");
    menu.press(MenuKey::Right);
    run(0.5f, "frontend_track_next.bmp");
    menu.press(MenuKey::Accept);
    run(3, "frontend_car.bmp");
    menu.press(MenuKey::Accept);
    const auto r = menu.take_race_request();
    check(r.has_value(), "Bilderlauf endet mit RaceRequest");
}

// RACE MAP: was der Spielcode füllt. Streckenkarte im Hintergrund, Symbole der Rennarten statt der Platzhalter.
NFSU_TEST_DATA(frontend_race_map) {
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    Career career(load_career_events(ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"))));
    flow.set_career(&career);
    flow.set_skip_prolog(true);
    flow.press(MenuKey::Up);
    flow.press(MenuKey::Accept);
    flow.press(MenuKey::Accept);
    flow.update(500);
    check(flow.screen() == FrontEndFlow::Screen::UgMap && flow.background(), "RACE MAP mit Hintergrundpaket");
    if (!flow.background()) return;
    const PackagePlayer& back = *flow.background();
    const PackagePlayer& map = flow.player();
    auto shown = [](const PackagePlayer& p, const char* name) {
        const int o = p.package().find_object(feng_hash(name));
        return o >= 0 && p.state(size_t(o)).visible;
    };
    auto texture = [](const PackagePlayer& p, const char* name) {
        const int o = p.package().find_object(feng_hash(name));
        return o >= 0 ? p.state(size_t(o)).texture_hash : 0u;
    };
    const CareerEvent* first = career.event(flow.map_event());
    check(first && !first->stages.empty() && first->mode == 0, "Event 1 ist ein Rundkurs");
    if (!first || first->stages.empty()) return;
    const std::string id = std::to_string(first->stages[0].track);
    check(shown(back, "TrackImage") && shown(back, "TrackEffect") && !shown(back, "SprintImage") &&
              !shown(back, "SprintEffect"),
          "Rundkurs: TrackImage und TrackEffect, kein Sprintbild");
    check(texture(back, "TrackImage") == feng_hash("TRACK_" + id) &&
              texture(back, "TrackEffect") == feng_hash("TRACK_" + id + "_SPLINE"),
          "Karte und Linie der Strecke " + id);

    check(!shown(map, "master_thumb"), "Platzhalter master_thumb aus");
    int visible = 0, centred = 0, placeholders = 0;
    for (size_t i = 0; i < map.object_count(); ++i) {
        if (map.package().objects[i].hash != feng_hash("thumb") || !map.state(i).visible) continue;
        ++visible;
        const ObjectState& s = map.state(i);
        placeholders += s.texture_hash == 0;
        if (std::fabs(s.data.f(data_offset::Position)) < 1) {
            ++centred;
            check(s.texture_hash == feng_hash("MODE_ICON_CIRCUIT"), "gewähltes Symbol: MODE_ICON_CIRCUIT");
            // It pulses: 98.5 to 100 % of its size, half to full alpha (0x4f89d0).
            const float size = s.data.f(data_offset::Size) / 128;
            check(size > 0.98f && size < 1.001f && alpha_of(map, int(i)) >= 127,
                  "gewähltes Symbol in voller Größe nach 500 ms (Skript überschreibt die Lage nicht)");
        } else {
            check(std::fabs(std::fabs(s.data.f(data_offset::Position)) - 128) < 0.1f && alpha_of(map, int(i)) == 55,
                  "Nachbarn 128 daneben, verkleinert und blass");
        }
    }
    check(centred == 1 && visible >= 2 && visible <= 3 && placeholders == 0,
          "Symbolreihe: " + std::to_string(visible) + " sichtbar, ohne Platzhalter");

    // Kartennamen (0x4b92a0) und Symbole gibt es in den Daten für jedes Event.
    std::vector<uint32_t> maps, icons;
    for (const TextureImage& t : load_texture_packs(ChunkFile::load(path_join(game_dir, "Global/DYNTEX.BIN"))))
        if (is_track_map_texture(t.name)) maps.push_back(t.hash);
    for (const TextureImage& t : load_texture_packs(ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"))))
        icons.push_back(t.hash);
    auto has = [](const std::vector<uint32_t>& v, const std::string& name) {
        return std::find(v.begin(), v.end(), feng_hash(name)) != v.end();
    };
    int missing = 0;
    for (const CareerEvent& e : career.events()) {
        for (const CareerStage& s : e.stages) {
            if (!has(maps, track_map_background(s.track))) ++missing;
            if (!has(maps, "TRACK_" + std::to_string(s.track) + "_SPLINE")) ++missing;
        }
        if (!e.stages.empty() && !has(icons, mode_icon_name(e.mode, e.kind == 1))) ++missing;
    }
    check(missing == 0,
          "alle Karten, Linien und Symbole der Events vorhanden (fehlen " + std::to_string(missing) + ")");
}

namespace {
// Race map of a new career with its first events.
struct RaceMap {
    struct Icon {
        float x = 1e9f, width = 0;
        int alpha = 0;
    };
    FrontEndFlow flow;
    Career career;

    explicit RaceMap(const std::string& game_dir)
        : flow(FrontEndFlow::load(game_dir)),
          career(load_career_events(ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc")))) {
        flow.set_career(&career);
        flow.set_skip_prolog(true);
        for (const MenuKey key : {MenuKey::Up, MenuKey::Accept, MenuKey::Accept}) flow.press(key);
        flow.update(500);
    }
    bool open() const {
        const bool ok = flow.screen() == FrontEndFlow::Screen::UgMap && career.open_events().size() >= 3;
        check(ok, "race map with three events");
        return ok;
    }
    Icon icon(size_t event) const {
        const CareerEvent* e = career.event(career.open_events()[event]);
        const PackagePlayer& page = flow.player();
        size_t item = 0;
        for (size_t i = 0; i < page.object_count(); ++i) {
            if (page.package().objects[i].hash != feng_hash("thumb") || item++ != event) continue;
            const ObjectState& s = page.state(i);
            check(s.texture_hash == feng_hash(mode_icon_name(e->mode, e->kind == 1)), "icon of the event");
            return {s.data.f(data_offset::Position), s.data.f(data_offset::Size), int(alpha_of(page, int(i)))};
        }
        return {};
    }
};
}  // namespace

// The selected icon pulses (0x4f89d0).
NFSU_TEST_DATA(frontend_race_map_pulse) {
    RaceMap map(game_dir);
    if (!map.open()) return;
    int low = 255, high = 0;
    float narrowest = 1000, widest = 0;
    for (int i = 0; i < 80; ++i) {
        map.flow.update(1000.0f / 60);
        const RaceMap::Icon at = map.icon(0);
        low = std::min(low, at.alpha), high = std::max(high, at.alpha);
        narrowest = std::min(narrowest, at.width), widest = std::max(widest, at.width);
    }
    check(low >= 127 && low < 135 && high == 255, "alpha pulses from half to full");
    check(narrowest < 126.4f && narrowest > 126 && widest > 127.9f && widest < 128.1f,
          "size pulses from 98.5 to 100 %");
}

// The row scrolls to a new event within half a second (0x4f8910).
NFSU_TEST_DATA(frontend_race_map_scroll) {
    RaceMap map(game_dir);
    if (!map.open()) return;
    map.flow.press(MenuKey::Right);
    float last = map.icon(1).x;
    check(std::fabs(last - 128) < 0.1f, "nothing has moved when the key goes down");
    bool steady = true;
    float middle = 0;
    for (int i = 0; i < 25; ++i) {
        map.flow.update(20);
        const float x = map.icon(1).x;
        steady = steady && x <= last + 0.01f && last - x < 12;
        last = x;
        if (i == 11) middle = x;
    }
    check(steady && middle > 40 && middle < 90, "it moves to the middle without a jump");
    check(std::fabs(last) < 0.1f, "and is there after half a second");

    // Pressed twice in a hurry: the second scroll goes on with the speed of the first one.
    map.flow.press(MenuKey::Left);
    for (int i = 0; i < 10; ++i) map.flow.update(20);
    const float before = map.icon(0).x;
    map.flow.update(5);
    const float speed = map.icon(0).x - before;
    map.flow.press(MenuKey::Right);
    const float turn = map.icon(0).x;
    map.flow.update(5);
    check(speed > 0.5f && std::fabs((map.icon(0).x - turn) - speed) < 0.3f,
          "a new key on the way does not stop the row");
    map.flow.update(600);
    check(std::fabs(map.icon(1).x) < 0.1f, "and it arrives where the last key pointed");
}

// Car selection: maker icons in the row, the logo of the model, and a list with ends.
NFSU_TEST_DATA(frontend_car_row) {
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    flow.press(MenuKey::Accept);
    flow.press(MenuKey::Accept);
    check(flow.screen() == FrontEndFlow::Screen::CarSelect && flow.car() == "GOLF",
          "car selection starts with the GOLF");
    std::vector<uint32_t> pictures;
    for (const TextureImage& t : load_texture_packs(ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"))))
        pictures.push_back(t.hash);
    auto known = [&](uint32_t hash) { return std::find(pictures.begin(), pictures.end(), hash) != pictures.end(); };
    int cars = 0, bad = 0;
    for (std::string last; flow.car() != last && cars < 100; ++cars) {
        last = flow.car();
        const PackagePlayer& page = flow.player();
        const int logo = page.package().find_object(feng_hash("SecondaryCarLogo"));
        if (logo < 0 || !page.state(size_t(logo)).visible || !known(page.state(size_t(logo)).texture_hash)) ++bad;
        int middle = 0;
        for (size_t i = 0; i < page.object_count(); ++i) {
            const ObjectState& s = page.state(i);
            if (page.package().objects[i].hash != feng_hash("car_thumb") || !s.visible) continue;
            if (!known(s.texture_hash)) ++bad;
            middle += std::fabs(s.data.f(data_offset::Position)) < 1;
        }
        if (middle != 1) ++bad;
        flow.press(MenuKey::Right);
        flow.update(600);
    }
    check(cars == 20 && bad == 0, "20 cars without a profile, each with logo and maker (" + std::to_string(cars) +
                                      ", " + std::to_string(bad) + " wrong)");
}

// Karriere im Menü ohne Grafik: GO UNDERGROUND -> Knotenpunkt -> Karte -> Briefing -> Startwunsch, Rückwege.
NFSU_TEST_DATA(frontend_career_flow) {
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    Career career(load_career_events(ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"))));
    flow.set_career(&career);
    flow.set_skip_prolog(true);  // GO UNDERGROUND ohne Prolog (Entwicklerschalter des Originals)
    check(flow.career_start_car() == "MIATA", "Startauto CarTypeInfo-Index 2: " + flow.career_start_car());
    flow.press(MenuKey::Up);  // QuickRace -> UndergroundMode
    flow.press(MenuKey::Accept);
    check(flow.screen() == FrontEndFlow::Screen::UgMenu && career.active() && career.status(0) == EventStatus::Won,
          "GO UNDERGROUND: neue Karriere (Überspring-Pfad), Knotenpunkt");
    check(flow.take_save_request(), "neue Karriere will gespeichert werden");
    flow.press(MenuKey::Accept);
    check(flow.screen() == FrontEndFlow::Screen::UgMap && flow.map_event() == 1, "RACE MAP: Karte, Event 1 gewählt");
    flow.press(MenuKey::Right);
    check(flow.map_event() == 2, "rechts blättert zu Event 2");
    flow.press(MenuKey::Accept);
    check(flow.screen() == FrontEndFlow::Screen::UgBriefing, "Annehmen öffnet das Briefing");
    flow.press(MenuKey::Accept);  // Fokus MEDIUM
    const auto start = flow.take_career_start();
    check(start && start->event_id == 2 && start->difficulty == 1, "MEDIUM startet Event 2 auf Schwierigkeit 1");
    check(!flow.take_career_start(), "Startwunsch nur einmal");
    flow.press(MenuKey::Back);
    check(flow.screen() == FrontEndFlow::Screen::UgMap, "Zurück: Briefing -> Karte");
    flow.press(MenuKey::Back);
    check(flow.screen() == FrontEndFlow::Screen::UgMenu, "Zurück: Karte -> Knotenpunkt");
    flow.press(MenuKey::Back);
    check(flow.screen() == FrontEndFlow::Screen::MainMenu, "Zurück: Knotenpunkt -> Hauptmenü");
    flow.press(MenuKey::Up);
    flow.press(MenuKey::Accept);
    check(flow.screen() == FrontEndFlow::Screen::UgMenu && !flow.take_save_request(),
          "zweites GO UNDERGROUND setzt fort");
}
