// Stadt zeichnen (Paket world_render): Streamingtabellen, Sektionswahl, Ansichtsflags, Detailstufen,
// Texturmaterial gegen echte Dateien. Erwartungswerte aus Caliko06 docs/re/track.md und assets.md
// und aus dem Dekompilat (Adressen an den Prüfungen).
//
// Bildbelege (braucht eine Grafikkarte, deshalb nur auf Wunsch):
//   set NFSU_SHOT_DIR=<ordner>   [NFSU_SHOT_TRACKS=1001:0,33,66;1201:3]
//   nfsu_test.exe <spiel> world_render_shots
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>
#include <sstream>
#include <string>

#include "assets/chunk.h"
#include "assets/scenery.h"
#include "assets/scenery_lod.h"
#include "assets/texture_material.h"
#include "assets/track.h"
#include "assets/track_data.h"
#include "assets/track_stream.h"
#include "check.h"
#include "core/file.h"
#include "core/hash.h"
#include "gfx/device.h"
#include "gfx/model.h"
#include "gfx/texture_cache.h"
#include "platform/window.h"
#include "scene/city.h"
#include "scene/world_view.h"

using namespace nfsu;
using nfsu::test::check;

namespace {
std::string str(size_t v) {
    return std::to_string(v);
}
}  // namespace

NFSU_TEST_DATA(world_track_stream_1001) {
    const TrackStream s = load_track_stream(ChunkFile::load(path_join(game_dir, "Tracks/TRACKB1001.lzc")), 1001);
    // track.md "Structures" / barricade-Notiz: 401 Zeilen zu 0x38 Byte, 101 Grenzpolygone (Flow 3).
    check(s.rows.size() == 401, "TRACKB1001: " + str(s.rows.size()) + " Streamingzeilen (erwartet 401)");
    check(s.boundaries.size() == 101, "TRACKB1001: " + str(s.boundaries.size()) + " Sichtbereiche (erwartet 101)");
    check(s.always.size() == 1 && s.always[0] == 2601, "TRACKB1001: Immer-Liste 0x34154 = {2601}");

    std::set<int16_t> ids;
    size_t file1 = 0;
    for (const StreamRow& r : s.rows) {
        ids.insert(r.id);
        if (r.file_index == 1) ++file1;
    }
    check(ids.size() == s.rows.size(), "TRACKB1001: Zeilen-ids eindeutig");
    check(file1 == 400, "TRACKB1001: 400 Blöcke in Datei 1 (STREAML1RA.BUN), " + str(file1));
    for (int special : {2400, 2499, 2500, 2600})
        check(ids.count(int16_t(special)) == 1,
              "TRACKB1001: feste Sektion " + std::to_string(special) + " hat eine Zeile");

    // Name = Buchstabe (id / 100, 'A' = 1) + id % 100 (track.md: "letter 'A'..'T' + digit").
    size_t bad_name = 0;
    for (const StreamRow& r : s.rows) {
        if (r.id <= 0) continue;
        const std::string expect = std::string(1, char('@' + r.id / 100)) + std::to_string(r.id % 100);
        if (r.name != expect) ++bad_name;
    }
    check(bad_name == 0, "TRACKB1001: Zeilennamen passen zur id (" + str(bad_name) + " falsch)");

    const std::vector<Vec3> route = load_track_path(ChunkFile::load(path_join(game_dir, "Tracks/TRACKB1001.lzc")));
    size_t inside = 0;
    for (const Vec3& p : route)
        if (s.find_boundary(p.x, p.y) >= 0) ++inside;
    check(inside == route.size(),
          "TRACKB1001: alle " + str(route.size()) + " Routenknoten liegen in einem Sichtbereich (" + str(inside) + ")");
}

NFSU_TEST_DATA(world_stream_blocks_1001) {
    // Jeder Block ist eine lückenlose Chunk-Folge in STREAML1RA.BUN; zusammen enthalten sie alle 423 Sektionen,
    // Block 2499 (X99) allein 85 kleine Sektionen.
    const TrackStream s = load_track_stream(ChunkFile::load(path_join(game_dir, "Tracks/TRACKB1001.lzc")), 1001);
    const ChunkFile bun = ChunkFile::load(path_join(game_dir, "Tracks/STREAML1RA.BUN"));
    size_t sections = 0, bad = 0, x99 = 0;
    for (const StreamRow& r : s.rows) {
        if (r.id <= 0) continue;
        try {
            const ByteView range = bun.bytes().sub(r.offset, r.size);
            size_t n = 0;
            for (const Chunk& c : bun.children(range))
                if (c.id == 0x80034100) ++n;
            sections += n;
            if (r.id == 2499) x99 = n;
        } catch (const std::exception&) {
            ++bad;
        }
    }
    check(bad == 0, "STREAML1RA: Blöcke kacheln lückenlos (" + str(bad) + " falsch)");
    check(sections == 423, "STREAML1RA: " + str(sections) + " Sektionen in den Blöcken (erwartet 423)");
    check(x99 == 85, "STREAML1RA: Block 2499 mit " + str(x99) + " Sektionen (erwartet 85)");

    std::set<int16_t> ids;
    size_t dup = 0;
    for (const ScenerySection& sec : load_scenery_sections(bun))
        if (!ids.insert(sec.id).second) ++dup;
    check(dup == 0, "STREAML1RA: Sektions-ids eindeutig (" + str(dup) + " doppelt)");
}

NFSU_TEST_DATA(world_track_infos) {
    const ChunkFile g = ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN"));
    const std::vector<TrackInfo> t = load_track_infos(g);
    // assets.md: TrackInfoTable 0x34201 mit 31 Strecken.
    check(t.size() == 31, "GLOBALB: " + str(t.size()) + " Strecken (erwartet 31)");
    std::map<int, std::string> region;
    for (const TrackInfo& i : t) region[i.id] = i.region;
    check(region[1001] == "L1RA", "GLOBALB: 1001 liegt in L1RA (" + region[1001] + ")");
    check(region[1201] == "L1RB", "GLOBALB: 1201 liegt in L1RB (" + region[1201] + ")");
    check(region[1099] == "L1RX", "GLOBALB: 1099 (Teststrecke) liegt in L1RX (" + region[1099] + ")");
}

NFSU_TEST_DATA(world_texture_materials) {
    std::map<uint32_t, TextureMaterial> m;
    for (const TextureMaterial& x :
         load_texture_materials(ChunkFile::load(path_join(game_dir, "Tracks/STREAML1RA.BUN"))))
        m[x.hash] = x;
    auto get = [&](const char* name) { return m.count(string_hash(name)) ? m[string_hash(name)] : TextureMaterial{}; };
    // Straße: weder Alphatest noch Mischen (Alpha ist im Original die Nässemaske, worldreflect.efx).
    check(m.count(string_hash("RDP_ROAD_AA")) && !get("RDP_ROAD_AA").alpha_test &&
              get("RDP_ROAD_AA").blend == TextureBlend::None,
          "RDP_ROAD_AA: undurchsichtig, kein Alphatest");
    check(get("ORG_FERN24").alpha_test, "ORG_FERN24: Alphatest (+0x55 = 1)");
    check(get("SGN_FUZZ_DELI_NEON").blend == TextureBlend::Additive, "SGN_FUZZ_DELI_NEON: additiv (+0x56 = 2)");
    check(get("ORG_FLOWERRED").blend == TextureBlend::Alpha, "ORG_FLOWERRED: Alphamischung (+0x56 = 1)");
    size_t test = 0, add = 0, alpha = 0;
    for (const auto& [h, x] : m) {
        (void)h;
        test += x.alpha_test;
        add += x.blend == TextureBlend::Additive;
        alpha += x.blend == TextureBlend::Alpha;
    }
    check(test > 50 && add > 50 && alpha > 20,
          "STREAML1RA: " + str(test) + " Alphatest, " + str(alpha) + " gemischt, " + str(add) + " additiv");
}

NFSU_TEST_DATA(world_scenery_lods) {
    const ChunkFile bun = ChunkFile::load(path_join(game_dir, "Tracks/STREAML1RA.BUN"));
    const std::vector<std::vector<SlotLod>> lods = load_scenery_lods(bun);
    const std::vector<ScenerySection> secs = load_scenery_sections(bun);
    check(lods.size() == secs.size(), "STREAML1RA: Schwellen für jede Sektion (" + str(lods.size()) + ")");
    size_t slots = 0, single16 = 0, bad = 0;
    for (size_t i = 0; i < lods.size() && i < secs.size(); ++i) {
        if (lods[i].size() != secs[i].slots.size()) ++bad;
        for (const SlotLod& l : lods[i]) {
            ++slots;
            if (l.min_size[0] == 16 && l.min_size[1] == 0) ++single16;
        }
    }
    check(bad == 0, "STREAML1RA: Slotzahlen gleich");
    // Häufigster Fall: eine Stufe ab 16 Bildpunkten.
    check(single16 * 2 > slots, "STREAML1RA: " + str(single16) + " von " + str(slots) + " Slots mit Schwelle 16");
}

NFSU_TEST(world_view_rules) {
    const uint32_t fwd = player_view_flags(false), back = player_view_flags(true);
    check(fwd == 0x1a && back == 0x16, "Ansichtsflags vorwärts 0x1a, rückwärts 0x16 (0x53e290)");
    check(placement_visible(fwd, 0x60) && placement_visible(fwd, 0x00) && placement_visible(fwd, 0x220),
          "Platzierungen 0x60, 0x00, 0x220 sichtbar");
    check(!placement_visible(fwd, 0x42), "Spiegelkopie 0x42 in der Spieleransicht verborgen");
    check(!placement_visible(fwd, 0x08) && placement_visible(fwd, 0x04), "vorwärts: 0x08 verborgen, 0x04 sichtbar");
    check(!placement_visible(back, 0x04) && placement_visible(back, 0x08), "rückwärts: 0x04 verborgen, 0x08 sichtbar");
    check(!placement_visible(fwd, 0x10), "Flag 0x10 immer verborgen");

    // 0x445e10: r = 10 + 4; Abstand 100 -> d = 86 -> 800 * 14 / 86 = 130.2 -> 130.
    const Vec3 eye{0, 0, 0}, ahead{1, 0, 0};
    check(projected_size(eye, ahead, {100, 0, 0}, 10, 800) == 130, "projizierte Größe 130 bei 100 m");
    check(projected_size(eye, ahead, {20, 0, 0}, 10, 800) == 800, "projizierte Größe = F innerhalb 2 r");
    check(projected_size(eye, ahead, {-100, 0, 0}, 10, 800) == 0, "hinter der Kamera 0");
    check(projected_size(eye, ahead, {-10, 0, 0}, 10, 800) == 800, "knapp hinter der Kamera noch sichtbar");

    const int16_t th[6] = {60, 16, 0, 0, 16, 16};
    const bool two[6] = {true, true, false, false, true, true};
    check(choose_lod(th, two, 100) == 0 && choose_lod(th, two, 30) == 1, "Stufe 0 ab 60, Stufe 1 ab 16");
    check(choose_lod(th, two, 10) == -1 && choose_lod(th, two, 1) == -1, "unter 16 und unter 2 nichts");
    // Blickmatrix: Blick entlang +y, ein Punkt bei +x liegt in der rechtshändigen Z-oben-Welt rechts
    // (Ansichtsraum x > 0) und ein Punkt darüber oben (y > 0). D3DXMatrixLookAtLH lieferte x < 0 (gespiegelt).
    const Mat4 v = world_view_matrix({0, 0, 0}, {0, 1, 0});
    auto view_x = [&](Vec3 p) { return p.x * v.m[0][0] + p.y * v.m[1][0] + p.z * v.m[2][0] + v.m[3][0]; };
    auto view_y = [&](Vec3 p) { return p.x * v.m[0][1] + p.y * v.m[1][1] + p.z * v.m[2][1] + v.m[3][1]; };
    check(view_x({1, 1, 0}) > 0 && view_y({0, 1, 1}) > 0, "Blickmatrix: rechts ist rechts, oben ist oben");
    const Mat4 l = Mat4::look_at({0, 0, 0}, {0, 1, 0}, {0, 0, 1});
    bool same = true;
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j) same = same && std::fabs(l.m[i][j] - v.m[i][j]) < 1e-6f;
    check(same, "Mat4::look_at gleich world_view_matrix (keine Spiegelung)");
    const bool gap[6] = {false, true, false, true, false, false};
    const int16_t th2[6] = {100, 0, 16, 0, 0, 0};
    check(choose_lod(th2, gap, 5) == 1, "fehlende Stufe 0 wird übersprungen");
}

NFSU_TEST_DATA(world_section_selection_1001) {
    const TrackStream s = load_track_stream(ChunkFile::load(path_join(game_dir, "Tracks/TRACKB1001.lzc")), 1001);
    std::set<int16_t> present;
    std::vector<int16_t> all;
    for (const ScenerySection& sec :
         load_scenery_sections(ChunkFile::load(path_join(game_dir, "Tracks/STREAML1RA.BUN")))) {
        // Geladen wären 2600 und die Immer-Liste, keine fremden Rennüberlagerungen.
        if (sec.id > 2600 && sec.id < 2700 && sec.id != 2601) continue;
        present.insert(sec.id);
        all.push_back(sec.id);
    }
    const std::vector<Vec3> route = load_track_path(ChunkFile::load(path_join(game_dir, "Tracks/TRACKB1001.lzc")));
    const int b = s.find_boundary(route[0].x, route[0].y);
    check(b >= 0, "Start von 1001 liegt in Sichtbereich " + std::to_string(b >= 0 ? s.boundaries[size_t(b)].id : -1));
    const std::vector<int16_t> ids = select_sections(s, b, all, [&](int16_t id) { return present.count(id) != 0; });
    std::set<int16_t> got(ids.begin(), ids.end());
    check(got.count(2600) && got.count(2601), "Start: 2600 und 2601 gezeichnet");
    size_t overlay = 0;
    for (int16_t id : ids)
        if (id > 2601 && id < 2700) ++overlay;
    check(overlay == 0, "Start: keine fremden Rennüberlagerungen");
    check(ids.size() > 10 && ids.size() < present.size() / 2,
          "Start: " + str(ids.size()) + " von " + str(present.size()) + " Sektionen gezeichnet");
    const std::vector<int16_t> outside =
        select_sections(s, -1, all, [&](int16_t id) { return present.count(id) != 0; });
    size_t bad = 0;
    for (int16_t id : outside)
        if (id % 100 >= 10) ++bad;
    check(!outside.empty() && bad == 0, "außerhalb: nur id % 100 < 10 (" + str(outside.size()) + " Sektionen)");
    const std::vector<int16_t> wanted = wanted_sections(s, b, false);
    check(wanted.size() >= 5 && wanted[0] == 2500 && wanted[4] == 2601,
          "Wunschliste beginnt mit 2500, 2400, 2600, 2499, 2601");
}

// ---- Bildbelege ----

namespace {

// "1001:0,33,66" = Routenknoten; "1001:@x,y,z,dx,dy" = Blick von (x+dx, y+dy, z) auf (x, y, z).
struct ShotSpec {
    int track;
    std::vector<int> nodes;
    bool look_at_point = false;
    float p[5] = {};
};

std::vector<ShotSpec> parse_specs(const char* text) {
    std::vector<ShotSpec> out;
    std::stringstream all(text);
    std::string part;
    while (std::getline(all, part, ';')) {
        const size_t colon = part.find(':');
        if (colon == std::string::npos) continue;
        ShotSpec s{std::atoi(part.substr(0, colon).c_str()), {}};
        std::string rest = part.substr(colon + 1);
        if (!rest.empty() && rest[0] == '@') {
            s.look_at_point = true;
            rest = rest.substr(1);
        }
        std::stringstream nodes(rest);
        std::string n;
        int k = 0;
        while (std::getline(nodes, n, ',')) {
            if (s.look_at_point && k < 5)
                s.p[k++] = float(std::atof(n.c_str()));
            else if (!s.look_at_point)
                s.nodes.push_back(std::atoi(n.c_str()));
        }
        if (s.look_at_point) s.nodes = {-1};
        out.push_back(s);
    }
    return out;
}

}  // namespace

NFSU_TEST(world_render_shots) {
    const char* dir = std::getenv("NFSU_SHOT_DIR");
    if (!dir || !*dir) {
        std::printf("     (übersprungen, NFSU_SHOT_DIR nicht gesetzt)\n");
        return;
    }
    const char* spec_env = std::getenv("NFSU_SHOT_TRACKS");
    const std::vector<ShotSpec> specs = parse_specs(spec_env && *spec_env ? spec_env : "1001:0,33,66;1201:3");

    Window window("nfsu world_render", 1024, 768);
    Device device(window.handle(), window.width(), window.height());
    IDirect3DDevice9* d3d = device.get();
    for (const ShotSpec& spec : specs) {
        TextureCache textures(d3d);
        City city(d3d, textures, game_dir, spec.track);
        check(city.has_track(), "Strecke " + std::to_string(spec.track) + ": " + str(city.section_count()) +
                                    " Sektionen, " + str(city.missing_texture_count()) + " Texturen fehlen");
        std::string missing;
        for (uint32_t h : city.missing_textures()) {
            char buf[16];
            std::snprintf(buf, sizeof(buf), " %08x", h);
            missing += buf;
        }
        std::printf("     fehlende Textur-Hashes:%s\n", missing.c_str());
        const std::vector<Vec3> route = load_track_path(
            ChunkFile::load(path_join(game_dir, "Tracks/TRACKB" + std::to_string(spec.track) + ".lzc")));
        for (int node : spec.nodes) {
            Vec3 eye, target;
            std::string label;
            if (spec.look_at_point) {
                target = {spec.p[0], spec.p[1], spec.p[2]};
                eye = {spec.p[0] + spec.p[3], spec.p[1] + spec.p[4], spec.p[2]};
                label = "punkt_" + std::to_string(int(spec.p[3])) + "_" + std::to_string(int(spec.p[4]));
            } else {
                const size_t i = size_t(node) % route.size(), j = (i + 2) % route.size();
                eye = route[i];
                target = route[j];
                eye.z = city.height_near(eye) + 2.5f;
                target.z = city.height_near(target) + 1.5f;
                label = std::to_string(node);
            }

            CityView view;
            view.eye = eye;
            view.forward = normalize(target - eye);
            view.view = world_view_matrix(eye, target);
            view.projection = Mat4::perspective(0.9f, float(device.width()) / float(device.height()), 0.5f, 3000.0f);
            view.viewport_width = float(device.width());
            view.flags = player_view_flags(false);

            window.pump_messages();
            if (!device.begin_frame(City::clear_color())) {
                check(false, "Gerät verloren");
                return;
            }
            setup_fixed_function(d3d);
            city.draw(d3d, textures, view);
            d3d->EndScene();
            const std::string path = path_join(dir, "world_" + std::to_string(spec.track) + "_" + label + ".bmp");
            const bool saved = device.save_screenshot(path);
            d3d->Present(nullptr, nullptr, nullptr, nullptr);
            const CityDrawStats& st = city.last_stats();
            check(saved && st.placements > 0 && st.sky,
                  path + ": Bereich " + std::to_string(st.boundary_id) + ", " + str(st.sections) + " Sektionen, " +
                      str(st.placements) + " Platzierungen (LOD " + str(st.culled_lod) + ", Pyramide " +
                      str(st.culled_frustum) + ", Flags " + str(st.culled_mask) + " verworfen)");
        }
    }
}
