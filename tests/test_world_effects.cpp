// Weltdarstellung zweite Runde (Paket world_render): Effektwahl, Spiegelansicht, Scheinwerfer, UV-Verschiebung,
// Texturanimation, Lampen-Flares. Erwartungswerte aus dem Dekompilat bzw. dem Speicherabbild (Adressen an den
// Prüfungen) und aus den Spieldaten.
//
// Bildbelege bei Nacht mit Auto, Scheinwerfer und Spiegelung (braucht eine Grafikkarte, nur auf Wunsch):
//   set NFSU_SHOT_DIR=<ordner>   [NFSU_SHOT_TRACKS=1001:0,40,80;1201:5;1301:5]   [NFSU_SHOT_PLAIN=1]
//   nfsu_test.exe <spiel> world_night_shots
// NFSU_SHOT_PLAIN=1 zeichnet zum Vergleich mit Stufe 0 (keine Spiegelung, kein Scheinwerfer, keine Flares).
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <sstream>
#include <string>

#include "assets/chunk.h"
#include "assets/scenery.h"
#include "assets/scenery_flares.h"
#include "assets/scenery_lod.h"
#include "assets/solid.h"
#include "assets/texture_material.h"
#include "assets/track.h"
#include "check.h"
#include "core/file.h"
#include "gfx/device.h"
#include "gfx/model.h"
#include "gfx/texture_cache.h"
#include "physics/track_collision.h"
#include "platform/window.h"
#include "scene/car_model.h"
#include "scene/city.h"
#include "scene/world_effects.h"
#include "scene/world_view.h"

using namespace nfsu;
using nfsu::test::check;

namespace {
std::string str(size_t v) {
    return std::to_string(v);
}
std::string f2s(float v) {
    char b[32];
    std::snprintf(b, sizeof(b), "%.5f", v);
    return b;
}
bool approx(float a, float b, float eps = 1e-4f) {
    return std::fabs(a - b) <= eps;
}
Vec3 transform(const Mat4& m, Vec3 p, float& w) {
    w = p.x * m.m[0][3] + p.y * m.m[1][3] + p.z * m.m[2][3] + m.m[3][3];
    return {p.x * m.m[0][0] + p.y * m.m[1][0] + p.z * m.m[2][0] + m.m[3][0],
            p.x * m.m[0][1] + p.y * m.m[1][1] + p.z * m.m[2][1] + m.m[3][1],
            p.x * m.m[0][2] + p.y * m.m[1][2] + p.z * m.m[2][2] + m.m[3][2]};
}
}  // namespace

NFSU_TEST(world_effect_slots) {
    // Tabelle 0x701440 (Abbild): {1 -> 4}, {0x40 -> 2}, {0x80 -> 5}.
    check(mesh_effect(0) == WorldEffect::World, "Mesh-Flags 0 -> world.efx");
    check(mesh_effect(0x40) == WorldEffect::Reflect, "Mesh-Flags 0x40 -> worldreflect.efx");
    check(mesh_effect(0x4081) == WorldEffect::Bone,
          "Mesh-Flags 0x4081 (Zuschauer) -> worldbone.efx (erste Zeile gewinnt)");
    check(mesh_effect(0x80) == WorldEffect::Car, "Mesh-Flags 0x80 -> car.efx");
    check(mesh_effect(0x1000) == WorldEffect::World, "Mesh-Flags 0x1000 -> world.efx");

    WorldRenderOptions o;  // Stufe 3: Scheinwerfer 1, Spiegelung 2
    check(remap_effect(WorldEffect::World, true, o) == WorldEffect::Headlight, "0x706798: 0 -> 1");
    check(remap_effect(WorldEffect::Reflect, true, o) == WorldEffect::HeadlightReflect, "0x706798: 2 -> 3");
    check(remap_effect(WorldEffect::Bone, true, o) == WorldEffect::Bone, "0x706798: 4 bleibt");
    check(remap_effect(WorldEffect::Reflect, false, o) == WorldEffect::Reflect, "Spiegelung an, kein 0x200: 2 bleibt");
    o.road_reflection = 0;
    check(remap_effect(WorldEffect::Reflect, true, o) == WorldEffect::Headlight, "0x706818: 2 -> 1");
    check(remap_effect(WorldEffect::World, true, o) == WorldEffect::Headlight, "0x706818: 0 -> 1");
    check(remap_effect(WorldEffect::Reflect, false, o) == WorldEffect::World, "0x706898: 2 -> 0");
    o.headlights = 0;
    check(remap_effect(WorldEffect::World, true, o) == WorldEffect::World, "Scheinwerfer aus: 0 bleibt");
}

NFSU_TEST(world_reflection_view_rules) {
    const uint32_t r = reflection_view_flags(false);
    check(r == 0x858, "Spiegelansicht vorwärts: Flags 0x858 (0x53e290 mit eax 0x800)");
    check(placement_visible(r, 0x42), "Spiegelkopie 0x42 in der Spiegelung sichtbar");
    check(placement_visible(r, 0x40) && placement_visible(r, 0x60), "0x40 und 0x60 in der Spiegelung sichtbar");
    check(!placement_visible(r, 0x00) && !placement_visible(r, 0x20), "0x00 und 0x20 nicht in der Spiegelung");
    check(!placement_visible(0x1a, 0x42), "Spiegelkopie 0x42 nicht in der Spieleransicht");
    check(!placement_visible(r, 0x48), "Spiegelung vorwärts: 0x48 (nur rückwärts) verborgen");

    const int16_t th[6] = {200, 50, 10, 2, 16, 30};
    const bool all[6] = {true, true, true, true, true, true};
    check(choose_lod_for_view(r, th, all, 20) == 4, "Spiegelung: Stufe 4 ab Schwelle +0x20");
    check(choose_lod_for_view(r, th, all, 15) == -1, "Spiegelung: unter Schwelle 4 nichts (keine Stufe 0..3)");
    check(choose_lod_for_view(0x1a, th, all, 60) == 1, "Spieleransicht: erste Stufe 0..3 mit Schwelle <= Größe");
    check(choose_lod_for_view(0x1000, th, all, 40) == 5, "Spiegel 0x1000: Stufe 5");
    check(choose_lod_for_view(0x1a, th, all, 300, 2) == 1, "Qualitätsmodus 2: Stufe 0 -> nächste vorhandene");

    Mat4 m = Mat4::identity();
    m.m[3][2] = 70;
    const Mat4 rm = reflected_placement_matrix(m);
    float w;
    const Vec3 top = transform(rm, {0, 0, 5}, w);
    check(approx(top.z, 65.0f), "0x445ec0: +0x28 negiert, Punkt 5 m über dem Ursprung liegt 5 m darunter");
}

NFSU_TEST(world_headlight_projector) {
    // 0x40a4bd: ftol(2.5 * 10430.378) = 26075.
    check(int(2.5f * 10430.378f) == 26075, "Scheinwerfer-Öffnung 26075 Einheiten");
    Mat4 car = Mat4::identity();  // vorn x, links y, oben z
    car.m[3][0] = 100;
    car.m[3][1] = 50;
    car.m[3][2] = 10;
    const HeadlightProjector h = headlight_projector(car);
    check(approx(h.eye.x, 100) && approx(h.eye.y, 50) && approx(h.eye.z, 10.75f),
          "Auge 0.75 m über dem Auto (0x6b7c9c)");
    check(approx(std::atan2(-h.direction.z, h.direction.x) * 57.29578f, 5.7106f, 1e-3f),
          "Richtung 5.71 Grad nach unten (vorn - (0, 0, 0.1), 0x6b7ca8)");
    // 0x40dd00, Typ 8: halb_h = ftol(26075 * 0.5) = 13037, halb_v = ftol(26075 * 0.6002401 * 0.5) = 7825.
    const float a_h = 13037 * 6.28318530718f / 65536.0f, a_v = 7825 * 6.28318530718f / 65536.0f;
    check(approx(h.projection.m[0][0], std::cos(a_h) / std::sin(a_h)),
          "m00 = cot(13037 Einheiten) = " + f2s(h.projection.m[0][0]));
    check(approx(h.projection.m[1][1], -std::cos(a_v) / std::sin(a_v)),
          "m11 = -cot(7825 Einheiten) = " + f2s(h.projection.m[1][1]));
    check(approx(h.projection.m[2][2], 100.0f / 99.0f) && approx(h.projection.m[3][2], -100.0f / 99.0f),
          "nah 1 (0x6b7c94), fern 100 (0x702c90)");

    // Punkt 20 m auf der Achse: Texturkoordinate (0.5, 0.5), Rampe bei w * 0.005 + 0.5.
    const Vec3 p = h.eye + h.direction * 20.0f;
    float w;
    const Vec3 t = transform(headlight_texture_matrix(Mat4::identity(), h.view_projection), p, w);
    check(approx(t.x / w, 0.5f, 1e-3f) && approx(t.y / w, 0.5f, 1e-3f),
          "Achse -> Kegelmitte (0.5, 0.5), S = T(0.5, 0.5, 0)");
    check(approx(w, 20.0f, 1e-3f), "w = Tiefe vor dem Scheinwerfer (" + f2s(w) + ")");

    const auto ramp = headlight_ramp_texels();
    check(ramp[32] == 0 && ramp[33] == 0xffffffffu && ramp[48] == 0xffffffffu,
          "Rampe 0x40e560: 0..32 aus, 33..48 voll");
    check(ramp[49] == 0xefefefefu && ramp[62] == 0x1f1f1f1fu && ramp[63] == 0, "Rampe: 0xef.. bis 0x1f.., 63 = 0");
    // Licht beginnt bei u = 33/64 -> w = (33/64 - 0.5) / 0.005 = 3.1 m und endet bei w = 100 m.
    check(approx((33.0f / 64 - 0.5f) / 0.005f, 3.125f), "Scheinwerfer ab 3.1 m");
}

NFSU_TEST(world_game_camera) {
    // 0x40b780: x-Spalte s = f x oben (rechts in der Z-oben-Welt), y = f x s (unten), z = f; Verschiebung -Auge zuerst.
    const Mat4 v = game_look_at({0, 0, 0}, {1, 0, 0}, {0, 0, 1});
    float w;
    const Vec3 a = transform(v, {5, 0, 0}, w);
    check(approx(a.z, 5) && approx(a.x, 0) && approx(a.y, 0), "Blickachse = z");
    const Vec3 l = transform(v, {0, -1, 0}, w);
    check(approx(l.x, 1), "Weltrechts -> Ansichts-x (s = f x oben)");
    const Vec3 u = transform(v, {0, 0, 1}, w);
    check(approx(u.y, -1), "Weltoben -> Ansichts-y negativ (u = f x s); die Projektion negiert y wieder");
}

NFSU_TEST_DATA(world_texture_scroll_and_anim) {
    TextureMaterial m;
    m.scroll = 1;
    m.scroll_speed_u = 16384;
    m.scroll_speed_v = 0;
    UvOffset o = texture_scroll(m, 1.0f);
    check(approx(o.u, 0.5f) && approx(o.v, 0.0f), "Art 1, +0x5a = 16384, t = 1 s: u = 0.5 (0x40ec20)");
    o = texture_scroll(m, 3.0f);
    check(approx(o.u, 0.5f), "t = 3 s: frac(1.5) = 0.5");
    m.scroll_speed_u = -12288;
    o = texture_scroll(m, 1.0f);
    check(approx(o.u, -0.375f), "negativ: x - ftol(x), nicht abgerundet (-0.375)");
    m.scroll = 2;
    m.scroll_step = 256;  // 1 s je Stufe
    m.scroll_speed_u = 16384;
    o = texture_scroll(m, 1.7f);
    check(approx(o.u, 0.5f), "Art 2: t = ftol(1.7 / 1.0) = 1 -> u = 0.5");
    m.scroll = 3;
    m.scroll_static_u = 16384;
    m.scroll_static_v = -32768;
    o = texture_scroll(m, 99.0f);
    check(approx(o.u, -0.5f) && approx(o.v, 1.0f), "Art 3: fest, mal -1/32768 (0x6ccba0)");
    m.scroll = 0;
    o = texture_scroll(m, 5.0f);
    check(o.u == 0 && o.v == 0, "Art 0: keine Verschiebung");

    check(texture_anim_frame(2, 2, 1.6f) == 1, "TexAnim: ftol(2 * 1.6) % 2 = 1");
    check(texture_anim_frame(10, 14, 2.05f) == 6, "TexAnim: ftol(10 * 2.05) % 14 = 6");

    const ChunkFile stream = ChunkFile::load(path_join(game_dir, "Tracks/STREAML1RA.BUN"));
    const std::vector<TextureAnimation> anims = load_texture_animations(stream);
    std::map<std::string, const TextureAnimation*> by_name;
    for (const TextureAnimation& a : anims) by_name[a.name] = &a;
    check(anims.size() == 17, "STREAML1RA: 17 Texturanimationen (" + str(anims.size()) + ")");
    check(by_name.count("ANM_WATERA_") && by_name["ANM_WATERA_"]->frames.size() == 14 &&
              by_name["ANM_WATERA_"]->frames_per_second == 10,
          "ANM_WATERA_: 14 Bilder, 10 je Sekunde");
    check(by_name.count("SFX_TRAFFICLIGHTRED") && by_name["SFX_TRAFFICLIGHTRED"]->frames.size() == 2,
          "SFX_TRAFFICLIGHTRED: 2 Bilder");

    size_t scrolling = 0;
    for (const TextureMaterial& x : load_texture_materials(stream))
        if (x.scroll) ++scrolling;
    check(scrolling == 9, "STREAML1RA: 9 Texturen mit UV-Verschiebung (+0x52 != 0), " + str(scrolling));
}

NFSU_TEST_DATA(world_reflect_meshes_l1ra) {
    // Straßenstücke tragen Mesh-Flag 0x40 (worldreflect.efx), Spiegelkopien Platzierungsflag 0x40/0x42,
    // Detailstufe 4 für die Spiegelansicht ist bei gut einem Drittel der Slots vorhanden.
    const ChunkFile stream = ChunkFile::load(path_join(game_dir, "Tracks/STREAML1RA.BUN"));
    size_t reflect = 0, road_reflect = 0;
    for (const Solid& s : load_solids(stream)) {
        if (mesh_effect(s.mesh_flags) != WorldEffect::Reflect) continue;
        ++reflect;
        if (s.name.find("ROAD") != std::string::npos) ++road_reflect;
    }
    check(reflect == 109, "STREAML1RA: 109 Meshes mit Flag 0x40 (" + str(reflect) + ")");
    check(road_reflect * 2 > reflect, "davon die meisten Straßenstücke (" + str(road_reflect) + ")");
    size_t slots = 0, slots4 = 0, mirror_only = 0, in_reflection = 0;
    const uint32_t r = reflection_view_flags(false);
    for (const ScenerySection& sec : load_scenery_sections(stream)) {
        for (const SceneryModelSlot& s : sec.slots) {
            ++slots;
            if (s.lod_hashes[4]) ++slots4;
        }
        for (const ScenePlacement& p : sec.placements) {
            if ((p.flags & 0x42) == 0x42) ++mirror_only;
            if (placement_visible(r, p.flags)) ++in_reflection;
        }
    }
    check(slots == 6573 && slots4 == 2422,
          "Slots " + str(slots) + ", mit Stufe 4: " + str(slots4) + " (erwartet 6573, 2422)");
    check(mirror_only == 470, "Platzierungen mit 0x42 (Spiegelkopien): " + str(mirror_only));
    check(in_reflection > 5000, "in der Spiegelansicht sichtbar: " + str(in_reflection));
}

NFSU_TEST_DATA(world_lamp_flares_1001) {
    const ChunkFile trackb = ChunkFile::load(path_join(game_dir, "Tracks/TRACKB1001.lzc"));
    const std::vector<LampFlareSection> secs = load_lamp_flares(trackb);
    size_t n = 0, type9 = 0, down = 0, bad_id = 0;
    for (const LampFlareSection& s : secs) {
        if (s.id % 100 > 9) ++bad_id;  // 0x544e90 zeichnet nur solche Sektionen
        for (const LampFlare& f : s.lamps) {
            ++n;
            if (f.type == 9) ++type9;
            if (approx(f.direction.z, -1.0f) && f.enabled) ++down;
        }
    }
    check(n == 425, "TRACKB1001: 425 Lampen (Kopf +0x30), " + str(n));
    const LampFlare& first = secs.front().lamps.front();
    check(type9 == 425 && down == 416, "alle Typ 9 und an, 416 mit Richtung (0, 0, -1): " + str(type9) + ", " +
                                           str(down) + ", erste Richtung " + f2s(first.direction.x) + " " +
                                           f2s(first.direction.y) + " " + f2s(first.direction.z) + " Typ " +
                                           std::to_string(first.type));
    check(secs.size() == 26 && secs.front().id == 101 && secs.back().id == 1305, "26 Sektionen 101..1305");
    check(bad_id == 0, "alle Sektionen mit id % 100 < 10");

    float mz = 0;
    check(lamp_mirror_height(10.0f, 2.0f, mz) && approx(mz, -6.0f), "Spiegelhöhe g - (z - g) = -6");
    check(!lamp_mirror_height(2.02f, 2.0f, mz), "unter 0.05 m (0x6cc964) keine Spiegelung");

    // 9 Lampen sind geneigt (Daten). Lampe 8.5 m über dem Auge, 50 m entfernt, Blick zur Lampe.
    LampFlareInput lamp;
    lamp.position = {0, 50, 10};
    lamp.direction = {0, 0, -1};
    lamp.type = 9;
    FlareView v;
    v.eye = {0, 0, 1.5f};
    v.forward = {0, 1, 0};
    v.right = {1, 0, 0};
    v.up = {0, 0, 1};
    const Mat4 view = game_look_at(v.eye, lamp.position, {0, 0, 1});
    v.view_projection = view * game_projection_ydown(12000, 0.75f, 1.0f, 0.5f, 3000.0f);
    v.focal = 640.0f;
    FlareQuad q[2];
    check(lamp_flare_quads(lamp, v, 0, 1.0f, q) == 1, "Typ 9: eine Lage (0x6f4150 + 9 * 8: {0x6f40d8, 0})");
    const Vec3 d = v.eye - lamp.position;
    const float facing = dot(normalize(d), Vec3{0, 0, -1});  // Lampe zeigt nach unten, Auge darunter
    const float size = 30 + 70 * facing;                     // 0x6f40d8: 30 .. 100, exp 1
    // k = Tiefe der Lampe (nicht der zur Kamera gezogenen Mitte) / Brennweite = 50 / 640, in [0.001, 0.1].
    const float half = size * std::min(0.1f, 50.0f / 640.0f) * 1.5f;
    const float got = (q[0].corner[1].x - q[0].corner[0].x) * 0.5f;
    check(approx(got, half, 1e-3f), "halbe Kante = Größe * k * 1.5 = " + f2s(half) + " (ist " + f2s(got) + ")");
    check(q[0].texture_hash == 0x3394fe62, "Textur HEADLIGHTGLOW (0x6f3ee8[2])");
    const uint32_t a = q[0].argb >> 24, r = (q[0].argb >> 16) & 0xff, g = (q[0].argb >> 8) & 0xff, b = q[0].argb & 0xff;
    check(r == 110 && g == 100 && b == 75 && a == uint32_t(110 + 40 * facing),
          "Farbe (110, 100, 75), Alpha lerp 110..150");
    // Spiegelung: z-Anteile von R und U mal 10, ohne 1.5.
    lamp.has_mirror = true;
    lamp.mirror_z = -6.0f;
    FlareQuad m[2];
    check(lamp_flare_quads(lamp, v, 2, 1.0f, m) <= 1, "Modus 2 liefert höchstens eine Lage");
}

// ---- Bildbelege bei Nacht ----

namespace {

struct NightSpec {
    int track;
    std::vector<int> nodes;
};

std::vector<NightSpec> parse_night(const char* text) {
    std::vector<NightSpec> out;
    std::stringstream all(text);
    std::string part;
    while (std::getline(all, part, ';')) {
        const size_t colon = part.find(':');
        if (colon == std::string::npos) continue;
        NightSpec s{std::atoi(part.substr(0, colon).c_str()), {}};
        std::stringstream nodes(part.substr(colon + 1));
        std::string n;
        while (std::getline(nodes, n, ',')) s.nodes.push_back(std::atoi(n.c_str()));
        out.push_back(s);
    }
    return out;
}

// Schreibt eine Zieltextur (A8R8G8B8) als 24-Bit-BMP.
bool save_texture(Device& device, GfxTexture* tex, const std::string& path) {
    if (!tex) return false;
#ifdef _WIN32
    IDirect3DDevice9* d3d = device.get();
    ComPtr<IDirect3DSurface9> src, copy;
    if (FAILED(tex->GetSurfaceLevel(0, src.put()))) return false;
    D3DSURFACE_DESC desc;
    src->GetDesc(&desc);
    if (FAILED(d3d->CreateOffscreenPlainSurface(desc.Width, desc.Height, desc.Format, D3DPOOL_SYSTEMMEM, copy.put(),
                                                nullptr)) ||
        FAILED(d3d->GetRenderTargetData(src.get(), copy.get())))
        return false;
    D3DLOCKED_RECT lr;
    if (FAILED(copy->LockRect(&lr, nullptr, D3DLOCK_READONLY))) return false;
    const uint32_t w = desc.Width, h = desc.Height, row = (w * 3 + 3) & ~3u;
    std::vector<uint8_t> bmp(54 + size_t(row) * h);
    auto put32 = [&](size_t at, uint32_t v) { std::memcpy(&bmp[at], &v, 4); };
    bmp[0] = 'B';
    bmp[1] = 'M';
    put32(2, uint32_t(bmp.size()));
    put32(10, 54);
    put32(14, 40);
    put32(18, w);
    put32(22, h);
    bmp[26] = 1;
    bmp[28] = 24;
    for (uint32_t y = 0; y < h; ++y) {
        const uint8_t* s = static_cast<const uint8_t*>(lr.pBits) + size_t(y) * lr.Pitch;
        uint8_t* d = &bmp[54 + size_t(h - 1 - y) * row];
        for (uint32_t x = 0; x < w; ++x) std::memcpy(d + x * 3, s + x * 4, 3);
    }
    copy->UnlockRect();
    return write_file(path, bmp.data(), bmp.size());
#else
    (void)device;
    const render::TextureData data = tex->lock(0, true);
    if (!data.bits) return false;
    const uint32_t w = tex->width(), h = tex->height(), row = (w * 3 + 3) & ~3u;
    const bool bgra = tex->format() == render::Format::BGRA8 || tex->format() == render::Format::BGRX8;
    std::vector<uint8_t> bmp(54 + size_t(row) * h);
    auto put32 = [&](size_t at, uint32_t v) { std::memcpy(&bmp[at], &v, 4); };
    bmp[0] = 'B';
    bmp[1] = 'M';
    put32(2, uint32_t(bmp.size()));
    put32(10, 54);
    put32(14, 40);
    put32(18, w);
    put32(22, h);
    bmp[26] = 1;
    bmp[28] = 24;
    for (uint32_t y = 0; y < h; ++y) {
        const uint8_t* s = static_cast<const uint8_t*>(data.bits) + size_t(y) * data.pitch;
        uint8_t* d = &bmp[54 + size_t(h - 1 - y) * row];
        for (uint32_t x = 0; x < w; ++x) {
            d[x * 3 + 0] = bgra ? s[x * 4 + 0] : s[x * 4 + 2];
            d[x * 3 + 1] = s[x * 4 + 1];
            d[x * 3 + 2] = bgra ? s[x * 4 + 2] : s[x * 4 + 0];
        }
    }
    tex->unlock(0);
    return write_file(path, bmp.data(), bmp.size());
#endif
}

}  // namespace

NFSU_TEST(world_night_shots) {
    const char* dir = std::getenv("NFSU_SHOT_DIR");
    if (!dir || !*dir) {
        std::printf("     (übersprungen, NFSU_SHOT_DIR nicht gesetzt)\n");
        return;
    }
    const char* spec_env = std::getenv("NFSU_SHOT_TRACKS");
    const char* plain_env = std::getenv("NFSU_SHOT_PLAIN");
    const bool plain = plain_env && *plain_env == '1';
    const std::vector<NightSpec> specs = parse_night(spec_env && *spec_env ? spec_env : "1001:0,40,80;1201:5;1301:5");

    Window window("nfsu world_render nacht", 1024, 768);
    Device device(window.handle(), window.width(), window.height());
    GfxDevice* d3d = device.get();
    for (const NightSpec& spec : specs) {
        TextureCache textures(d3d);
        City city(d3d, textures, game_dir, spec.track);
        city.keep_device_resources(true);  // Spiegelziel nach draw noch lesen (kein Reset in diesem Test)
        const CarCatalog catalog(game_dir);
        catalog.upload_textures(textures);
        const CarModel car(d3d, textures, assemble_car(catalog, "RX7", CarOptions()));
        const ChunkFile trackb =
            ChunkFile::load(path_join(game_dir, "Tracks/TRACKB" + std::to_string(spec.track) + ".lzc"));
        const std::vector<Vec3> route = load_track_path(trackb);
        const TrackCollision collision = TrackCollision::load(trackb);
        for (int node : spec.nodes) {
            const size_t i = size_t(node) % route.size(), j = (i + 1) % route.size();
            Vec3 pos = route[i];
            if (!collision.ground_height_at(pos.x, pos.y, pos.z)) pos.z = city.height_near(pos);
            const Vec3 fwd = normalize(Vec3{route[j].x - pos.x, route[j].y - pos.y, 0});
            Mat4 car_world = Mat4::identity();  // Zeilen vorn, links, oben, Position
            car_world.m[0][0] = fwd.x;
            car_world.m[0][1] = fwd.y;
            car_world.m[1][0] = -fwd.y;
            car_world.m[1][1] = fwd.x;
            car_world.m[3][0] = pos.x;
            car_world.m[3][1] = pos.y;
            car_world.m[3][2] = pos.z + car.ground_offset();
            const Vec3 eye = pos - fwd * 7.5f + Vec3{0, 0, 2.3f};
            const Vec3 target = pos + fwd * 6.0f + Vec3{0, 0, 0.9f};

            CityView view;
            view.eye = eye;
            view.forward = normalize(target - eye);
            view.view = world_view_matrix(eye, target);
            view.projection = Mat4::perspective(0.9f, float(device.width()) / float(device.height()), 0.5f, 3000.0f);
            view.viewport_width = float(device.width());
            view.flags = player_view_flags(false);
            view.time = 1.0f + float(node) * 0.25f;
            if (plain) {
                view.options.headlights = 0;
                view.options.road_reflection = 0;
                view.options.light_glow = 0;
            }
            CarScene car_scene;
            car_scene.view = view.view;
            car_scene.projection = view.projection;
            view.draw_cars = [&](GfxDevice* dev) {
                CarPose pose;
                pose.body = car_world;
                car.draw(dev, textures, car_scene, pose);
            };
            if (!plain) {
                view.headlight_car = &car_world;
                view.draw_reflected_cars = [&](GfxDevice* dev) {
                    CarPose pose;
                    pose.body = reflected_placement_matrix(car_world);
                    car.draw(dev, textures, car_scene, pose);
                };
            }

            window.pump_messages();
            if (!device.begin_frame(City::clear_color())) {
                check(false, "Gerät verloren");
                return;
            }
            city.draw(d3d, textures, view);
            const std::string base = path_join(
                dir, "nacht_" + std::to_string(spec.track) + "_" + std::to_string(node) + (plain ? "_stufe0" : ""));
            const bool saved = device.save_screenshot(base + ".bmp");
            if (!plain) save_texture(device, city.reflection_texture(), base + "_spiegel.bmp");
            device.end_frame(false);
            const CityDrawStats& st = city.last_stats();
            check(saved && st.placements > 0,
                  base + ": Bereich " + std::to_string(st.boundary_id) + ", " + str(st.placements) +
                      " Platzierungen, Spiegelung " + str(st.reflected_placements) + ", Scheinwerfer " +
                      str(st.headlight_placements) + ", Gruppen world/hl/refl/hlrefl/bone " +
                      str(st.groups_by_effect[0]) + "/" + str(st.groups_by_effect[1]) + "/" +
                      str(st.groups_by_effect[2]) + "/" + str(st.groups_by_effect[3]) + "/" +
                      str(st.groups_by_effect[4]) + ", Flares " + str(st.flares) + " + " + str(st.reflected_flares));

            // NFSU_SHOT_BENCH=1: 200 Bilder mit und ohne Freigabe des Spiegelziels je Bild (City::draw Ende).
            const char* bench = std::getenv("NFSU_SHOT_BENCH");
            if (bench && *bench == '1') {
                for (int keep = 1; keep >= (plain ? 1 : 0); --keep) {
                    city.keep_device_resources(keep != 0);
                    const auto t0 = std::chrono::steady_clock::now();
                    for (int k = 0; k < 200; ++k) {
                        window.pump_messages();
                        if (!device.begin_frame(City::clear_color())) break;
                        city.draw(d3d, textures, view);
                        device.end_frame();
                    }
                    const double ms =
                        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() /
                        200.0;
                    std::printf("     Bildzeit %s: %.3f ms (%s)\n", base.c_str(), ms,
                                keep ? "Spiegelziel behalten" : "Spiegelziel je Bild neu");
                }
                city.keep_device_resources(true);
            }
        }
    }
}
