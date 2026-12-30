// Rennanzeige (engine/hud): Formeln gegen Werte aus Speed.exe, Paket HUD_SingleRace.fng, Bilder.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "assets/chunk.h"
#include "assets/texture_pack.h"
#include "assets/track_data.h"
#include "check.h"
#include "core/file.h"
#include "frontend/feng_hash.h"
#include "frontend/feng_renderer.h"
#include "gfx/device.h"
#include "hud/hud.h"
#include "hud/hud_formulas.h"
#include "hud/hud_model.h"
#include "hud/track_map.h"
#include "platform/window.h"
#include "validation/png.h"

using namespace nfsu;
using namespace nfsu::hud;
using nfsu::test::check;

namespace {

// DXT-Block (8 Byte Farbe) nach RGBA, Alpha aus DXT3/5 extra. Nur für die Ausgabe zum Ansehen.
void dxt_color(const uint8_t* b, uint8_t out[16][4], bool dxt1) {
    const uint16_t c0 = uint16_t(b[0] | b[1] << 8), c1 = uint16_t(b[2] | b[3] << 8);
    int pal[4][4];
    auto rgb565 = [](uint16_t c, int* o) {
        o[0] = ((c >> 11) & 31) * 255 / 31;
        o[1] = ((c >> 5) & 63) * 255 / 63;
        o[2] = (c & 31) * 255 / 31;
        o[3] = 255;
    };
    rgb565(c0, pal[0]);
    rgb565(c1, pal[1]);
    for (int k = 0; k < 3; ++k) {
        if (!dxt1 || c0 > c1) {
            pal[2][k] = (2 * pal[0][k] + pal[1][k]) / 3;
            pal[3][k] = (pal[0][k] + 2 * pal[1][k]) / 3;
        } else {
            pal[2][k] = (pal[0][k] + pal[1][k]) / 2;
            pal[3][k] = 0;
        }
    }
    pal[2][3] = 255;
    pal[3][3] = (dxt1 && c0 <= c1) ? 0 : 255;
    const uint32_t bits = uint32_t(b[4] | b[5] << 8 | b[6] << 16 | b[7] << 24);
    for (int i = 0; i < 16; ++i)
        for (int k = 0; k < 4; ++k) out[i][k] = uint8_t(pal[(bits >> (2 * i)) & 3][k]);
}

std::vector<uint8_t> decode_rgba(const TextureImage& t) {
    std::vector<uint8_t> out(size_t(t.width) * t.height * 4);
    if (t.format == PixelFormat::A8R8G8B8 || t.format == PixelFormat::X8R8G8B8) {
        for (size_t i = 0; i < size_t(t.width) * t.height; ++i) {
            const uint8_t* p = &t.pixels[i * 4];  // B, G, R, A
            out[i * 4 + 0] = p[2];
            out[i * 4 + 1] = p[1];
            out[i * 4 + 2] = p[0];
            out[i * 4 + 3] = t.format == PixelFormat::A8R8G8B8 ? p[3] : 255;
        }
        return out;
    }
    const size_t block = t.format == PixelFormat::DXT1 ? 8 : 16;
    const int bw = (t.width + 3) / 4, bh = (t.height + 3) / 4;
    for (int by = 0; by < bh; ++by)
        for (int bx = 0; bx < bw; ++bx) {
            const uint8_t* b = &t.pixels[(size_t(by) * bw + bx) * block];
            uint8_t px[16][4];
            dxt_color(b + (block == 16 ? 8 : 0), px, t.format == PixelFormat::DXT1);
            if (t.format == PixelFormat::DXT3) {
                for (int i = 0; i < 16; ++i) px[i][3] = uint8_t(((b[i / 2] >> (4 * (i & 1))) & 15) * 17);
            } else if (t.format == PixelFormat::DXT5) {
                int a[8] = {b[0], b[1]};
                for (int k = 2; k < 8; ++k)
                    a[k] = a[0] > a[1] ? ((8 - k) * a[0] + (k - 1) * a[1]) / 7
                                       : (k < 6 ? ((6 - k) * a[0] + (k - 1) * a[1]) / 5 : (k == 6 ? 0 : 255));
                uint64_t bits = 0;
                for (int k = 0; k < 6; ++k) bits |= uint64_t(b[2 + k]) << (8 * k);
                for (int i = 0; i < 16; ++i) px[i][3] = uint8_t(a[(bits >> (3 * i)) & 7]);
            }
            for (int i = 0; i < 16; ++i) {
                const int x = bx * 4 + i % 4, y = by * 4 + i / 4;
                if (x < t.width && y < t.height)
                    for (int k = 0; k < 4; ++k) out[(size_t(y) * t.width + x) * 4 + k] = px[i][k];
            }
        }
    return out;
}

// Texturen als PNG auf grauem Grund (Alpha gemischt), nur zum Ansehen bei der Arbeit.
void dump_textures(const std::string& file, const std::string& dir) {
    const ChunkFile f = ChunkFile::load(file);
    for (const TextureImage& t : load_texture_packs(f)) {
        const std::vector<uint8_t> rgba = decode_rgba(t);
        std::vector<uint8_t> rgb(size_t(t.width) * t.height * 3);
        for (size_t i = 0; i < size_t(t.width) * t.height; ++i) {
            const int a = rgba[i * 4 + 3];
            for (int c = 0; c < 3; ++c) rgb[i * 3 + c] = uint8_t((rgba[i * 4 + c] * a + 64 * (255 - a)) / 255);
        }
        validation::write_png(path_join(dir, t.name + ".png"), t.width, t.height, rgb);
    }
}

}  // namespace

// Nur mit NFSU_HUD_DUMP=<ordner>: Texturen der Rennanzeige als PNG.
NFSU_TEST(hud_texture_dump) {
    const char* dir = std::getenv("NFSU_HUD_DUMP");
    if (!dir || !*dir) return;
    for (const char* rel : {"Global/INGAMEB.BUN", "Global/HUDTEX.BIN", "Global/DYNTEX.BIN"})
        dump_textures(path_join(game_dir, rel), dir);
    check(true, "Texturen ausgegeben");
}

namespace {
bool approx(float a, float b, float eps = 1e-3f) {
    return std::fabs(a - b) <= eps;
}
std::string f2(float v) {
    char b[32];
    std::snprintf(b, sizeof(b), "%.4f", v);
    return b;
}
}  // namespace

// Nadelwinkel CalcAngleForRPM 0x4a0ea0 mit den Bereichen aus 0x6cc934..0x6cc950 und 0x6cc80c.
NFSU_TEST(hud_tach_formulas) {
    check(approx(tach_needle_degrees(0, 8000), 44), "8000er Skala: 0 U/min -> 44 Grad");
    check(approx(tach_needle_degrees(8000, 8000), 215), "8000er Skala: Ende -> 215 Grad");
    check(approx(tach_needle_degrees(4000, 8000), 129.5f),
          "8000er Skala: Hälfte -> 129.5 (" + f2(tach_needle_degrees(4000, 8000)) + ")");
    check(approx(tach_needle_degrees(12000, 8000), 215), "über dem Ende begrenzt");
    check(approx(tach_needle_degrees(0, 9000), 50) && approx(tach_needle_degrees(9000, 9000), 210), "9000er: 50..210");
    check(approx(tach_needle_degrees(0, 10000), 45) && approx(tach_needle_degrees(10000, 10000), 225),
          "10000er: 45..225");
    check(approx(turbo_needle_degrees(-1), 30) && approx(turbo_needle_degrees(1), 219), "Turbo 0x4a1460: 30..219");
    // Angle16_Sin 0x564b10 gegen sin
    for (int a = 0; a < 65536; a += 997) {
        const float ref = float(std::sin(a * 2.0 * 3.14159265358979 / 65536.0));
        if (!approx(angle16_sin(uint16_t(a)), ref, 2e-5f)) {
            check(false, "Angle16_Sin bei " + std::to_string(a));
            return;
        }
    }
    check(true, "Angle16_Sin stimmt auf 2e-5 mit sin überein");
    check(degrees_to_angle16(90) == 16383 || degrees_to_angle16(90) == 16384,
          "90 Grad -> 0x4000 (" + std::to_string(degrees_to_angle16(90)) + ")");
    // Zifferblätter 0x432a30
    check(tach_faces(8000, 7000).lines == "3RDPERSON_8500LINES" && tach_faces(8000, 7000).red == "3RDPERSON_7000RED",
          "8000/7000 -> 8500LINES, 7000RED");
    check(tach_faces(10000, 9200).lines == "3RDPERSON_10500LINES" && tach_faces(10000, 9200).red == "3RDPERSON_9000RED",
          "10000/9200 -> 10500LINES, 9000RED");
    check(tach_faces(7000, 6000).lines == "3RDPERSON_7500LINES" && tach_faces(7000, 6000).red == "3RDPERSON_6000RED",
          "7000/6000 -> 7500LINES, 6000RED");
    check(tach_faces(8000, 6000).red.empty(), "8500LINES mit Rot unter 6500: 0x432a30 setzt nichts");
    // Gang 0x6fb7b0
    check(gear_char(game_gear_from(-1)) == 'R' && gear_char(game_gear_from(0)) == 'N' &&
              gear_char(game_gear_from(1)) == '1' && gear_char(game_gear_from(6)) == '6',
          "Gänge R, N, 1, 6");
    check(gear_char(-1) == 'A' && gear_char(9) == 'X', "Tabelle: -1 'A', unbekannt 'X'");
    // Tempo: abgeschnitten (0x674898), 3.6 bzw. 2.237
    check(speed_display(27.7777f, true) == 99, "27.7777 m/s -> 99 km/h (abgeschnitten)");
    check(speed_display(-10.0f, false) == 22, "-10 m/s -> 22 mph (Betrag, 2.237)");
    // Schaltlicht 0x6fff58 / 0x6fff60
    check(!shift_light_on(6600, 7000, 0, 2, true) && shift_light_on(6700, 7000, 0, 2, true),
          "Schaltlicht ab 7000 - 0.95 * 360 = 6658");
    check(!shift_light_on(6900, 7000, 0, 2, false), "Schaltlicht nur im Schaltmodus");
}

// Countdown 0x434d10 / 0x434dd0 / 0x4a8000, Platz 0x6ee6f8.
NFSU_TEST(hud_text_formulas) {
    // Countdown mit 0.9 s je Ziffer (Rennen +0xc, 0x6b79e0)
    check(countdown_number(-1, -1, 0.9f) == 0, "kein Countdown -> 0");
    check(countdown_number(0, -1, 0.9f) == 3 && countdown_number(3599, -1, 0.9f) == 3, "0..0.9 s -> 3");
    check(countdown_number(3600, -1, 0.9f) == 2 && countdown_number(7200, -1, 0.9f) == 1, "dann 2, 1");
    check(countdown_number(10800, -1, 0.9f) == 4, "nach 2.7 s -> 4 (GO)");
    check(countdown_number(10800, 0, 0.9f) == 4 && countdown_number(10800, 3601, 0.9f) == 0, "GO bis 0.9 s nach Start");
    check(approx(countdown_progress(1800, -1, 0.9f), 0.5f) && approx(countdown_progress(5400, -1, 0.9f), 0.5f),
          "Fortschritt je Ziffer");
    check(approx(countdown_progress(10800, 1800, 0.9f), 0.5f) && approx(countdown_progress(0, 4000, 0.9f), 1.0f),
          "Fortschritt GO, begrenzt auf 1");
    // Alpha cos(90 Grad * p) über die Sinusreihe von 0x564b10: die nach x^9 abgebrochene Reihe liegt bei
    // pi/2 knapp über 1 (Restglied -x^11/11!), ftol -> 255.
    check(countdown_alpha(0) == 255, "Alpha bei p = 0: " + std::to_string(countdown_alpha(0)));
    check(countdown_alpha(1) == 0, "Alpha bei p = 1: " + std::to_string(countdown_alpha(1)));
    check(std::abs(countdown_alpha(0.5f) - 180) <= 1, "Alpha bei p = 0.5: " + std::to_string(countdown_alpha(0.5f)));
    check(approx(countdown_scale(0), 1) && approx(countdown_scale(1), 3), "Größe 1 + 2p");
    check(position_suffix_hash(1) == 0xbc4ce12f && position_suffix_hash(10) == 0xbcdd9448 &&
              position_suffix_hash(4) == 0x46573b3f,
          "Endungen aus 0x6ee6f8");
}

// Sprachtexte, die die Widgets setzen, gibt es in English.bin.
NFSU_TEST_DATA(hud_language) {
    const frontend::LanguageTable lang =
        frontend::LanguageTable::load(ChunkFile::load(path_join(game_dir, "Languages/English.bin")));
    auto text = [&](uint32_t h) {
        const std::u16string* s = lang.find(h);
        return s ? frontend::to_utf8(*s) : std::string("(fehlt)");
    };
    const struct {
        uint32_t hash;
        const char* what;
    } labels[] = {{0x8569a25f, "km/h"},          {0x8569ab44, "mph"},        {0xbc4ce12f, "1st"},
                  {0x63eb6a03, "2nd"},           {0x2b9adc01, "GO"},         {0x049a8afc, "Wrong Way"},
                  {0xc246a543, "ausgeschieden"}, {0x61c9b7a2, "keine Zeit"}, {0x1f98f615, "Ende"}};
    for (const auto& l : labels) {
        const std::u16string* s = lang.find(l.hash);
        check(s != nullptr, std::string("Sprachtext ") + l.what + ": '" + text(l.hash) + "'");
    }
}

// Paket und Widgets: Sichtbarkeit nach Maske, Nadel, Countdown, Falschfahrt.
NFSU_TEST_DATA(hud_model) {
    const std::vector<frontend::FengPackage> pkgs = load_ingame_packages(game_dir);
    const frontend::FengPackage& pkg = single_race_package(pkgs);
    check(pkg.objects.size() > 80, "HUD_SingleRace.fng: " + std::to_string(pkg.objects.size()) + " Objekte");
    HudModel m(pkg);
    const HudScreen& s = m.screen();
    const int needle = s.find("3rdPersonNeedle"), cd = s.find_hash(0x2da220aa), ww = s.find("WrongWayText");
    const int turn = s.find("TurnIndicator"), lb = s.find("LBData_1");
    check(needle >= 0 && cd >= 0 && ww >= 0, "Objekte gefunden");
    check(!s.visible(needle) && !s.visible(turn), "nach dem Bau alles unsichtbar (0x4f6a10, SetFlags(~0) / (0))");

    HudState st;
    st.rpm = 4000;
    st.max_rpm = 8000;
    st.speed = 20;
    st.gear = 2;
    st.clock_ticks = 4000;
    st.countdown_begin = 4000;
    m.update(st, 1.0f / 60);
    const HudMask mask = m.mask();
    check((mask.lo & 0x40) && (mask.lo & 0x400) && (mask.lo & 0x200) && (mask.lo & 0x4000) && (mask.lo & 1),
          "Maske Einzelrennen: Tacho, Runden, Platz, Falschfahrt, Karte");
    check((mask.hi & 0x40000) && (mask.hi & 0x20000), "Maske hi: Nitro, Countdown");
    check(s.visible(needle) && !s.visible(turn) && !s.visible(lb), "Tacho sichtbar, TurnIndicator und Rangliste nicht");
    check(s.rotation_override(needle) && approx(*s.rotation_override(needle), 129.5f),
          "Nadel bei 4000/8000: 129.5 Grad");
    check(s.visible(cd) && s.player().state(cd).text == u"3", "Countdown zeigt 3");
    st.clock_ticks = 4000 + 10800;
    m.update(st, 1.0f / 60);
    check(s.visible(cd) && s.player().state(cd).label_hash == kCountdownGoLabel && !s.player().state(cd).has_text,
          "nach 2.7 s: GO");
    st.race_begin = st.clock_ticks;
    st.clock_ticks += 4000;
    m.update(st, 1.0f / 60);
    check(!s.visible(cd), "1 s nach dem Start: Countdown weg");
    const int gear = s.find("3rdPersonGear");
    check(s.player().state(gear).text == u"2" && (s.color(gear) & 0xffffff) == 0xff8040, "Gang 2 orange");
    check(!s.visible(ww), "Falschfahrt aus");
    st.wrong_way = true;
    m.update(st, 1.0f / 60);
    check(s.visible(ww) && s.script_running(ww, "FadeIn"), "Falschfahrt: FadeIn");
    for (int i = 0; i < 120; ++i) m.update(st, 1.0f / 60);
    check(s.script_running(ww, "Blink"), "Falschfahrt nach FadeIn: Blink");
    st.wrong_way = false;
    for (int i = 0; i < 180; ++i) m.update(st, 1.0f / 60);
    check(!s.visible(ww), "Falschfahrt endet mit FadeOut und Ausblenden");
    st.race_over = true;
    st.racer_state = 3;
    m.update(st, 1.0f / 60);
    const int ro = s.find("RaceOverMessage");
    check(s.visible(ro) && !s.visible(needle), "Rennende: Meldung statt Tacho (Maske 0x40004)");
}

// Time trial (0x4a1820, 0x4a1932..0x4a19ac): the lap clock shows the time left, zero ends nothing.
NFSU_TEST_DATA(hud_time_trial_limit) {
    const std::vector<frontend::FengPackage> pkgs = load_ingame_packages(game_dir);
    HudModel m(single_race_package(pkgs));
    const HudScreen& s = m.screen();
    const int lap = s.find("CurrentLapTime");
    HudState st;
    st.open_route = true;
    st.racers = 1;
    st.time_limit_ticks = 115 * kTicksPerSecond;  // event 7, easy
    st.clock_ticks = 2 * kTicksPerSecond;
    auto shows = [&](int32_t ticks_since_go, const char* expected) {
        st.lap_start_ticks = 5 * kTicksPerSecond;
        st.clock_ticks = st.lap_start_ticks + ticks_since_go;
        m.update(st, 1.0f / 60);
        const std::u16string& t = s.player().state(lap).text;
        std::string got;
        for (const char16_t c : t) got += static_cast<char>(c);
        check(got == expected, std::to_string(ticks_since_go) + " ticks after GO: '" + got + "'");
    };
    m.update(st, 1.0f / 60);
    check(lap >= 0 && s.player().state(lap).label_hash == 0x61c9b7a2 && !s.player().state(lap).has_text,
          "before GO the empty label");
    const int total = s.find("NumberLaps");
    check(total >= 0 && s.visible(total), "a time trial shows the lap total on an open route too");
    shows(0, " 1:55.00");
    shows(50 * kTicksPerSecond, " 1:05.00");
    shows(115 * kTicksPerSecond - 2000, " 0:00.50");
    shows(115 * kTicksPerSecond, " 0:00.00");
    shows(120 * kTicksPerSecond, "-0:05.00");
    check((m.mask().lo & 0x400) != 0, "the lap display stays after zero");
    st.time_limit_ticks = kNoTime;
    shows(50 * kTicksPerSecond, " 0:50.00");
    check(!s.visible(total), "a sprint without a limit hides the lap total");
}

// Without a lap total (0x4a1893..0x4a18e5) the word "Laps" begins 10 pixels behind the number, else it stays where the
// package has it.
NFSU_TEST_DATA(hud_lap_text_place) {
    const std::vector<frontend::FengPackage> pkgs = load_ingame_packages(game_dir);
    const ChunkFile english = ChunkFile::load(path_join(game_dir, "Languages\\English.bin"));
    std::vector<frontend::Font> fonts = frontend::load_fonts(english);
    for (frontend::Font& f : frontend::load_fonts(ChunkFile::load(path_join(game_dir, "Global\\GLOBALA.BUN"))))
        fonts.push_back(std::move(f));
    const frontend::LanguageTable language = frontend::LanguageTable::load(english);
    struct Place {
        float text_x, gap;
    };
    const auto place = [&](const HudState& st) {
        HudModel m(single_race_package(pkgs));
        m.measure_with(&fonts, &language);
        m.update(st, 1.0f / 60);
        const HudScreen& s = m.screen();
        const int text = s.find("LapText"), number = s.find("LapNumber");
        check(text >= 0 && number >= 0 && s.visible(text) && s.visible(number), "word and number are shown");
        const auto text_box = frontend::text_box(s.player(), text, &fonts, &language);
        const auto number_box = frontend::text_box(s.player(), number, &fonts, &language);
        check(text_box && number_box, "both can be measured");
        const float x = s.data(text).f(frontend::data_offset::Position);
        const float end = s.data(number).f(frontend::data_offset::Position) + number_box->x1;
        return Place{x, x + text_box->x0 - end};
    };
    HudState circuit;
    circuit.laps_total = 3;
    HudState sprint = circuit, free_run = circuit, trial = circuit;
    sprint.open_route = true;
    free_run.free_run = true;
    free_run.laps_done = 11;
    trial.open_route = true;
    trial.time_limit_ticks = 115 * kTicksPerSecond;

    const HudModel untouched(single_race_package(pkgs));
    const float package_x =
        untouched.screen().data(untouched.screen().find("LapText")).f(frontend::data_offset::Position);
    check(place(circuit).text_x == package_x, "circuit: the word stays");
    check(place(trial).text_x == package_x, "time trial on an open route: the word stays");
    check(place(sprint).text_x != package_x && approx(place(sprint).gap, 10.0f), "sprint: 10 pixels behind the number");
    check(approx(place(free_run).gap, 10.0f), "free run: 10 pixels behind the number, lap 12");
}

// Best lap (0x4a1a91..0x4a1ae0): zeros until a lap is done, in the style of the language.
NFSU_TEST_DATA(hud_best_lap) {
    const std::vector<frontend::FengPackage> pkgs = load_ingame_packages(game_dir);
    const auto shown = [&](int32_t best, TimeStyle style) {
        HudSettings settings;
        settings.time_style = style;
        HudModel m(single_race_package(pkgs), settings);
        HudState st;
        st.best_lap_ticks = best;
        m.update(st, 1.0f / 60);
        std::string text;
        for (const char16_t c : m.screen().player().state(m.screen().find("BestLapTime")).text)
            text += static_cast<char>(c);
        return text;
    };
    check(HudState().best_lap_ticks == kUnsetTicks, "a race starts without a best lap");
    const int32_t lap = 89 * kTicksPerSecond + 3520;
    check(shown(kUnsetTicks, TimeStyle::Points) == " 0:00.00" && shown(lap, TimeStyle::Points) == " 1:29.88",
          "English");
    check(shown(kUnsetTicks, TimeStyle::Colons) == " 0:00:00" && shown(lap, TimeStyle::Colons) == " 1:29:88", "German");
    check(shown(kUnsetTicks, TimeStyle::Quotes) == " 0'00\"00" && shown(lap, TimeStyle::Quotes) == " 1'29\"88",
          "French");
}

NFSU_TEST_DATA(hud_track_map) {
    TrackMapBounds b;
    check(load_track_map_bounds(ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN")), 1001, b),
          "Kartenrahmen 1001");
    check(approx(b.x0, 731.01f) && approx(b.y0, -358.95f) && approx(b.size, 1525),
          "1001: X0 731.01, Y0 -358.95, S 1525");
    check(select_map_mode(1) == 1 && select_map_mode(1, false) == 3 && select_map_mode(7) == 1, "SelectMode 0x42e4f0");
    const MapModeRow& r = map_mode_row(1);
    check(r.tilt == 0xd57a && approx(r.add_y, 75) && approx(r.alpha, 0.2f) && r.rotate && r.follow,
          "Modus 1 aus 0x5912b0");
    // Platzhalter (-234, 0), 128 x 128: Mitte (86, 240), Halbe 64.
    TrackMapView view(b, 1, 86, 240, 64, 64);
    HudState st;
    HudMapCar me;
    me.x = 1500;
    me.y = -1000;
    me.followed = me.human = true;
    st.cars.push_back(me);
    view.update(st, 0.016f);
    const std::vector<MapVertex> poly = view.map_polygon(st);
    bool inside = poly.size() >= 3;
    for (const MapVertex& v : poly)
        inside = inside && v.x >= 22 - 1e-3f && v.x <= 150 + 1e-3f && v.y >= 176 - 1e-3f && v.y <= 304 + 1e-3f;
    check(inside,
          "Kartenviereck auf das Rechteck 22..150 x 176..304 beschnitten (" + std::to_string(poly.size()) + " Ecken)");
    const std::vector<MapIcon> icons = view.icons(st);
    check(icons.size() == 1, "Spielersymbol auf der Karte");
}

// Bilder für Belege. Nur mit NFSU_HUD_SHOT=<ordner>, öffnet ein Fenster.
NFSU_TEST(hud_screenshots) {
    const char* dir = std::getenv("NFSU_HUD_SHOT");
    if (!dir || !*dir) return;
    Window window("nfsu hud test", 1024, 768);
    Device device(window.handle(), window.width(), window.height());
    Hud hud(device.get(), game_dir, 1001);
    hud.set_car(8000, 7000);  // RX-7-ähnlich: 8500er Skala, rot ab 7000

    const ChunkFile trackb = ChunkFile::load(path_join(game_dir, "Tracks/TRACKB1001.lzc"));
    const TrackData data = load_track_data(trackb);
    auto node = [&](size_t i) { return data.nodes[i % data.nodes.size()]; };

    HudState st;
    st.max_rpm = 8000;
    st.redline_rpm = 7000;
    st.laps_total = 2;
    st.racers = 4;
    st.countdown_begin = 1;
    st.has_start_line = true;
    st.start_x = node(0).x;
    st.start_y = node(0).y;
    st.start_heading = std::atan2(node(1).y - node(0).y, node(1).x - node(0).x);
    int32_t clock = 1;
    float route_pos = 0;
    auto place = [&](float speed_mps) {
        st.cars.clear();
        for (int k = 0; k < 4; ++k) {
            const size_t i = size_t(route_pos) + size_t(k * 3);
            HudMapCar c;
            c.x = node(i).x;
            c.y = node(i).y;
            c.heading = std::atan2(node(i + 1).y - node(i).y, node(i + 1).x - node(i).x);
            c.human = k == 1;
            c.followed = k == 1;
            st.cars.push_back(c);
            if (k == 1) st.camera_heading = c.heading;
        }
        st.speed = speed_mps;
    };
    auto run = [&](float seconds, const char* file) {
        // NOLINTNEXTLINE(clang-analyzer-security.FloatLoopCounter): Zeitschritte im Test
        for (float t = 0; t < seconds; t += 1.0f / 60) {
            window.pump_messages();
            clock += 4000 / 60;
            st.clock_ticks = clock;
            if (st.race_begin) st.race_ticks = clock - st.race_begin;
            hud.update(st, 1.0f / 60);
            if (device.begin_frame(0xff203040)) {
                hud.draw(full_screen(device.width(), device.height()));
                device.end_frame();
            }
        }
        if (file) check(device.save_screenshot(path_join(dir, file)), std::string("Bild ") + file);
    };
    place(0);
    st.rpm = 900;
    st.gear = 0;
    run(0.2f, "hud_countdown3.bmp");
    run(1.0f, "hud_countdown2.bmp");
    run(1.65f, "hud_countdown_go.bmp");
    st.race_begin = clock;
    st.lap_start_ticks = clock;
    for (int i = 0; i < 4; ++i) {
        route_pos += 1.5f;
        place(10.0f + 12.0f * float(i));
        st.gear = 1 + i;
        st.rpm = 2500.0f + 1500.0f * float(i);
        st.shift_up_rpm = 7000;
        st.shift_light_mode = true;
        st.position = 4 - i;
        st.nitro_seconds = 5;
        run(1.5f, (std::string("hud_drive") + char('1' + i) + ".bmp").c_str());
    }
    st.laps_done = 1;
    st.best_lap_ticks = 4000 * 151 + 1234;
    st.lap_start_ticks = clock - 4000 * 12;
    st.wrong_way = true;
    run(1.5f, "hud_wrongway.bmp");
    st.wrong_way = false;
    st.race_over = true;
    st.racer_state = 0;
    st.finished = true;
    run(2.0f, "hud_raceover.bmp");
}
