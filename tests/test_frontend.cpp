// Frontend-Leser gegen echte Spieldateien (FrontEnd/FrontB.lzc, Languages/English.bin, Global/*.BUN) und
// die Werte aus Caliko06 docs/re/frontend_menu.md, assets.md und tools/re/lang.py.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "assets/chunk.h"
#include "assets/texture_pack.h"
#include "check.h"
#include "core/file.h"
#include "core/hash.h"
#include "frontend/disclaimer_screen.h"
#include "frontend/feng_hash.h"
#include "frontend/feng_package.h"
#include "frontend/feng_player.h"
#include "frontend/feng_renderer.h"
#include "frontend/font.h"
#include "frontend/language.h"
#include "frontend/track_table.h"
#include "platform/os.h"

using namespace nfsu;
using namespace nfsu::frontend;
using nfsu::test::check;

namespace {
std::string hex(uint32_t v) {
    char b[16];
    std::snprintf(b, sizeof b, "0x%08x", v);
    return b;
}
}  // namespace

NFSU_TEST(frontend_hash) {
    // Caliko06 frontend_menu.md: Objekt "QuickRace" = 0xde511657, "UndergroundMode" = 0xd7ba6011.
    check(feng_hash("QuickRace") == 0xde511657u, "FEng-Hash QuickRace = 0xde511657");
    check(feng_hash("UndergroundMode") == 0xd7ba6011u, "FEng-Hash UndergroundMode = 0xd7ba6011");
    check(feng_hash("Init") == script::Init, "FEng-Hash Init = 0x1744b3");
    check(feng_hash("WHITE16X16") == 0xe2a5c626u, "FEng-Hash WHITE16X16 = TPK-Hash 0xe2a5c626");
}

NFSU_TEST_DATA(frontend_language) {
    const LanguageTable en = LanguageTable::load(ChunkFile::load(path_join(game_dir, "Languages/English.bin")));
    // Caliko06 frontend_menu.md: English.bin hat 3846 Paare, MU_MAIN_UNDERGROUND 0xc6fd2991 = "GO UNDERGROUND".
    check(en.size() == 3846, "English.bin: " + std::to_string(en.size()) + " Texte (erwartet 3846)");
    const std::u16string* ug = en.find(0xc6fd2991u);
    check(ug && *ug == u"GO UNDERGROUND", "MU_MAIN_UNDERGROUND = \"GO UNDERGROUND\"");
    const std::u16string* fr = en.find(string_hash("QUICKRACE_MODE_FREERUN"));
    check(fr && *fr == u"FREE RUN", "QUICKRACE_MODE_FREERUN 0xcc4e72b1 = \"FREE RUN\"");
    const std::u16string* market = en.find(string_hash(track_name_label(1001)));
    check(market && *market == u"Market Street", "TRACK_NAME_1001 = \"Market Street\"");
}

NFSU_TEST_DATA(frontend_fonts) {
    const std::vector<Font> fonts = load_fonts(ChunkFile::load(path_join(game_dir, "Languages/English.bin")));
    check(fonts.size() == 6, "English.bin: " + std::to_string(fonts.size()) + " Schriften (erwartet 6)");
    const Font* tt14 = find_font(fonts, feng_hash("ConduitMdITC_TT14i"));
    check(tt14 != nullptr, "Schrift conduitmditc_tt14i vorhanden");
    if (tt14) {
        check(tt14->glyphs.size() == 202,
              "TT14i: " + std::to_string(tt14->glyphs.size()) + " Zeichen (FNTF +0xa = 202)");
        check(tt14->line_height == 20.0f, "TT14i: Zeilenhöhe 20 (FNTF +0x12 + +0x13)");
        const Glyph* a = tt14->find(u'!');
        check(a && a->width == 5 && a->height == 12 && a->advance == 5, "TT14i: '!' 5 x 12, Vorschub 5");
    }
    const std::vector<Font> global = load_fonts(ChunkFile::load(path_join(game_dir, "Global/GLOBALA.BUN")));
    const Font* tt21 = find_font(global, feng_hash("ConduitMdITC_TT21i"));
    check(tt21 != nullptr, "GLOBALA.BUN: Schrift conduitmditc_tt21i vorhanden");
    if (tt21) check(tt21->line_height == 27.0f, "TT21i: Zeilenhöhe 27");
}

// Kerning (Speed.exe 1.4, 0x6387f0): glyphs move, widths do not (0x4f4e09 never finds a pair).
NFSU_TEST_DATA(frontend_font_kerning) {
    const std::vector<Font> fonts = load_fonts(ChunkFile::load(path_join(game_dir, "Languages/English.bin")));
    struct Want {
        const char* name;
        size_t pairs;
    };
    for (const Want& w : {Want{"font_arial", 78}, Want{"font_arial12", 101}, Want{"font_impact36", 271},
                          Want{"font_conduitmditctt38bi", 394}, Want{"ConduitMdITC_TT14i", 0}, Want{"lcd_let48", 0}}) {
        const Font* f = nullptr;
        for (const Font& x : fonts)
            if (x.hash == feng_hash(w.name)) f = &x;
        check(f && f->pairs.size() == w.pairs, std::string(w.name) + ": " + std::to_string(w.pairs) + " pairs");
        if (!f) continue;
        size_t used = 0;
        for (const Glyph& g : f->glyphs) used += g.pair_count;
        check(used == w.pairs, "every pair belongs to a glyph");
    }
    const Font* hud = find_font(fonts, feng_hash("font_conduitmditctt38bi"));
    if (!hud) return;
    const Glyph *p = hud->find(u'P'), *comma = hud->find(u',');
    const auto pair = hud->place(u"P,P");
    check(p && comma && pair.size() == 3 && pair[0].x == 0 && pair[1].x == float(p->advance - 5),
          "the comma after a P stands 5 closer");
    const auto reversed = hud->place(u",P");
    check(comma && reversed.size() == 2 && reversed[1].x == float(comma->advance), "the order of a pair counts");
    check(p && comma && hud->line_width(u"P,P") == float(2 * p->advance + comma->advance),
          "the width for centring and line breaks stays without kerning");
}

// The notice of the intro (LS_Disclaimer_PC.fng, 0x4de600).
NFSU_TEST_DATA(disclaimer_screen) {
    DisclaimerScreen screen(game_dir, "English");
    const PackagePlayer& page = screen.player();
    const int body = page.package().find_object(feng_hash("disclaimer_body"));
    check(body >= 0 && object_text(page.package().objects[size_t(body)], page.state(size_t(body)), &screen.language())
                               .rfind(u"The cars shown in this game", 0) == 0,
          "text from the language file");
    size_t missing = 0;
    for (const Resource& r : page.package().resources) {
        uint32_t hash = r.name_hash;
        if (r.kind == Resource::Font) {
            const Font* font = find_font(screen.fonts(), hash);
            hash = font ? font->texture_hash : 0;
        }
        bool found = false;
        for (const TextureImage& image : screen.images()) found = found || image.hash == hash;
        missing += !found;
    }
    check(missing == 0, "all pictures and fonts of the page are loaded (" + std::to_string(missing) + " missing)");
    for (int i = 0; i < 69; ++i) screen.update(0.1);
    check(!screen.finished(), "still there after 6.9 s");
    screen.update(0.2);
    check(screen.finished(), "over after 7 s");
}

NFSU_TEST_DATA(frontend_textures) {
    // Texturen, die MU_Main_PC.fng und die Schriften brauchen.
    struct Want {
        const char* file;
        const char* name;
    };
    const Want wants[] = {{"Global/GLOBALB.BUN", "WHITE16X16"},
                          {"Global/GLOBALB.BUN", "45CORNER"},
                          {"Global/GLOBALB.BUN", "NFSU_LOGO"},
                          {"Global/GLOBALB.BUN", "GRADIENT32X32"},
                          {"FrontEnd/FrontB.lzc", "ARROW3"},
                          {"FrontEnd/FrontB.lzc", "CIRCLE"},
                          {"Languages/LanguageTextures.bin", "CONDUITMDITC_TT14I"},
                          {"Global/GLOBALA.BUN", "CONDUITMDITC_TT21I"}};
    std::string loaded_file;
    std::vector<TextureImage> tex;
    for (const Want& w : wants) {
        if (loaded_file != w.file) {
            tex = load_texture_packs(ChunkFile::load(path_join(game_dir, w.file)));
            loaded_file = w.file;
        }
        const uint32_t h = feng_hash(w.name);
        const bool found = std::any_of(tex.begin(), tex.end(), [&](const TextureImage& t) { return t.hash == h; });
        check(found, std::string(w.file) + ": Textur " + w.name + " (" + hex(h) + ")");
    }
}

NFSU_TEST_DATA(frontend_package_main) {
    const std::vector<FengPackage> pkgs =
        load_feng_packages(ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc")));
    check(pkgs.size() > 100, "FrontB.lzc: " + std::to_string(pkgs.size()) + " FEng-Pakete");
    const FengPackage* main = find_package(pkgs, "MU_Main_PC.fng");
    check(main != nullptr, "MU_Main_PC.fng vorhanden");
    if (!main) return;
    // Caliko06 frontend_menu.md: Chunk-Hash 0x5b543f80, sechs Knöpfe.
    check(main->chunk_hash == 0x5b543f80u,
          "MU_Main_PC: Chunk-Hash " + hex(main->chunk_hash) + " (erwartet 0x5b543f80)");
    check(main->button_count == 6, "MU_Main_PC: Butn = " + std::to_string(main->button_count));
    const uint32_t buttons[] = {0xd7ba6011, 0xde511657, 0x70fbb1e4, 0x95ad096b, 0xa936c3a2, 0xf20e404a};
    size_t found = 0;
    for (uint32_t b : buttons) {
        const int i = main->find_object(b);
        if (i >= 0 && main->objects[i].is_button() && main->objects[i].type == ObjectType::String) ++found;
    }
    check(found == 6, "MU_Main_PC: 6 Knopf-Objekte (String, Flag 0x10000000) gefunden: " + std::to_string(found));
    const int qr = main->find_object(0xde511657);
    if (qr >= 0) {
        const FengObject& o = main->objects[qr];
        check(o.label_hash == 0x961626dbu, "QuickRace: Sprachtext MU_MAIN_QUICK_RACE 0x961626db");
        const Script* init = o.find_script(script::Init);
        check(init && init->length == 1400 && !init->tracks.empty(), "QuickRace: Init-Skript 1400 ms mit Spuren");
        if (init && !init->tracks.empty()) {
            const Track& color = init->tracks[0];
            // Grundwert Alpha 455, letzte Abweichung -200 bei 1400 ms -> sichtbar mit 255.
            check(color.offset == 0 && color.param_type == 6 && color.base.value[3] == 455 && !color.deltas.empty() &&
                      color.deltas.back().time == 1400 && int32_t(color.deltas.back().value[3]) == -200,
                  "QuickRace Init: Farbspur Grund 455, Abweichung -200 bei 1400 ms");
        }
        const Script* hl = o.find_script(feng_hash("HighLight"));
        check(hl && hl->events.size() == 1 && hl->events[0].message == message::Highlight,
              "QuickRace HighLight: Ereignis 0xabc08912 an den Leuchtbalken");
        if (hl && !hl->events.empty()) {
            const int bar = main->find_guid(hl->events[0].target_guid);
            check(bar >= 0 && main->objects[bar].name == "hightlight02", "Ereignisziel ist hightlight02");
        }
    }
    // Ressourcen: 9 Einträge, Typ 2 = Schrift.
    check(main->resources.size() == 9, "MU_Main_PC: 9 Ressourcen");
    if (main->resources.size() > 3)
        check(main->resources[3].kind == Resource::Font &&
                  main->resources[3].name_hash == feng_hash("ConduitMdITC_TT21i"),
              "Ressource 3 = Schrift ConduitMdITC_TT21i");
    // Eltern-Kind: White16x16(58) liegt in hightlight06.
    size_t with_parent = 0;
    for (const FengObject& o : main->objects)
        if (o.parent >= 0) ++with_parent;
    check(with_parent > 50, "MU_Main_PC: Kindobjekte mit aufgelöstem Elternteil: " + std::to_string(with_parent));
}

NFSU_TEST_DATA(frontend_all_packages) {
    // Jedes Paket der drei Dateien muss sich lesen und 5 s abspielen lassen (Robustheit von Leser und Player).
    size_t total = 0, objects = 0, scripts = 0;
    for (const char* rel : {"FrontEnd/FrontB.lzc", "Global/GLOBALB.BUN", "Global/InGameB.lzc"}) {
        const std::vector<FengPackage> pkgs = load_feng_packages(ChunkFile::load(path_join(game_dir, rel)));
        for (const FengPackage& p : pkgs) {
            PackagePlayer player(p);
            for (int k = 0; k < 50; ++k) player.update(100);
            objects += p.objects.size();
            for (const FengObject& o : p.objects) scripts += o.scripts.size();
        }
        total += pkgs.size();
    }
    check(total > 150, "FEng-Pakete gelesen und abgespielt: " + std::to_string(total) + " (" + std::to_string(objects) +
                           " Objekte, " + std::to_string(scripts) + " Skripte)");
}

NFSU_TEST_DATA(frontend_track_table) {
    const std::vector<TrackInfo> tracks = load_track_table(ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN")));
    // Caliko06 assets.md: 0x34201 hat 31 Zeilen.
    check(tracks.size() == 31, "Streckentabelle: " + std::to_string(tracks.size()) + " Zeilen (erwartet 31)");
    if (tracks.empty()) return;
    check(tracks[0].id == 1001 && tracks[0].allows(RaceMode::Circuit) && !tracks[0].allows(RaceMode::Sprint),
          "Strecke 1001: Rundkurs, kein Sprint");
    const size_t drift =
        std::count_if(tracks.begin(), tracks.end(), [](const TrackInfo& t) { return t.allows(RaceMode::Drift); });
    check(drift == 8, "8 Drift-Strecken (Maskenbit 8)");
}

// Schrift ohne Artefakte: Die Texturkoordinaten glyph_uv lassen jeden bilinearen Abgriff auf
// der Glyphe und ihrem Ein-Texel-Rand, und dieser Rand ist in den echten Schrifttexturen leer (Alpha 0). Vorher
// griff der Filter bis zu u - 2 bzw. u + Breite + 1, wo im Atlas schon die Nachbarglyphe liegt.
NFSU_TEST_DATA(frontend_glyph_uv) {
    std::vector<Font> fonts = load_fonts(ChunkFile::load(path_join(game_dir, "Languages/English.bin")));
    for (Font& f : load_fonts(ChunkFile::load(path_join(game_dir, "Global/GLOBALA.BUN")))) fonts.push_back(f);
    std::vector<TextureImage> tex;
    for (const char* file : {"Global/GLOBALA.BUN", "Languages/LanguageTextures.bin"})
        for (TextureImage& t : load_texture_packs(ChunkFile::load(path_join(game_dir, file)))) tex.push_back(t);
    int fonts_checked = 0, glyphs = 0, footprint_bad = 0, border_bad = 0;
    for (const Font& f : fonts) {
        const TextureImage* t = nullptr;
        for (const TextureImage& x : tex)
            if (_stricmp(x.name.c_str(), f.texture_name.c_str()) == 0) t = &x;
        if (!t || (t->format != PixelFormat::A8R8G8B8 && t->format != PixelFormat::DXT3)) continue;
        ++fonts_checked;
        const float tw = float(t->width), th = float(t->height);
        // Alpha eines Texels: DXT3 = 4x4-Blöcke zu 16 Byte, zuerst 8 Byte Alpha (4 Bit je Texel, zeilenweise).
        auto alpha = [&](int x, int y) -> int {
            if (x < 0 || y < 0 || x >= t->width || y >= t->height) return 0;
            if (t->format == PixelFormat::A8R8G8B8) return t->pixels[(size_t(y) * t->width + x) * 4 + 3];
            const size_t block = (size_t(y / 4) * (t->width / 4) + size_t(x / 4)) * 16;
            const int i = (y % 4) * 4 + (x % 4);
            const uint8_t b = t->pixels[block + i / 2];
            return ((i & 1) ? (b >> 4) : (b & 15)) * 17;
        };
        for (const Glyph& g : f.glyphs) {
            if (g.width == 0 || g.height == 0) continue;
            ++glyphs;
            const GlyphUv uv = glyph_uv(g, tw, th);
            // Bilinear: Abgriffe bei floor(c - 0,5) und +1; c liegt im Viereck zwischen u0 * B und u1 * B.
            const int lo_u = int(std::floor(uv.u0 * tw - 0.5f + 1e-4f)),
                      hi_u = int(std::floor(uv.u1 * tw - 0.5f - 1e-4f)) + 1;
            const int lo_v = int(std::floor(uv.v0 * th - 0.5f + 1e-4f)),
                      hi_v = int(std::floor(uv.v1 * th - 0.5f - 1e-4f)) + 1;
            if (lo_u < int(g.u) - 1 || hi_u > int(g.u) + g.width || lo_v < int(g.v) - 1 || hi_v > int(g.v) + g.height)
                ++footprint_bad;
            int edge = 0;
            for (int y = int(g.v) - 1; y <= int(g.v) + g.height; ++y)
                edge = std::max({edge, alpha(int(g.u) - 1, y), alpha(int(g.u) + g.width, y)});
            for (int x = int(g.u) - 1; x <= int(g.u) + g.width; ++x)
                edge = std::max({edge, alpha(x, int(g.v) - 1), alpha(x, int(g.v) + g.height)});
            if (edge > 0) ++border_bad;
        }
    }
    check(fonts_checked >= 2, std::to_string(fonts_checked) + " Schrifttexturen geprüft (DXT3 und A8R8G8B8)");
    check(footprint_bad == 0, std::to_string(glyphs) + " Zeichen: Abgriffe bleiben auf Glyphe und Rand (" +
                                  std::to_string(footprint_bad) + " darüber)");
    check(border_bad == 0, "Rand der Zellen leer: " + std::to_string(border_bad) + " von " + std::to_string(glyphs) +
                               " Zeichen mit Alpha am Rand");
}
