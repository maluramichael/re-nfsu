// Auto-Darstellung nach car.efx: Lichtaufbau (Kugelflächenfunktionen), Materialkonstanten, Cubemap-Seiten, Lackhaut.
// Erwartungswerte aus dem Disassembly von Speed.exe (Speicherabbild) und dem Dekompilat von Caliko06.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "assets/car_parts.h"
#include "assets/chunk.h"
#include "assets/solid.h"
#include "assets/texture_flags.h"
#include "assets/texture_pack.h"
#include "check.h"
#include "core/background.h"
#include "core/file.h"
#include "core/hash.h"
#include "gfx/car_environment.h"
#include "gfx/car_lighting.h"
#include "gfx/car_skin.h"
#include "gfx/device.h"
#include "gfx/texture_cache.h"
#include "physics/ground.h"
#include "platform/window.h"
#include "scene/car_model.h"
#include "wait_for_frame.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

std::string fmt(float v) {
    char b[32];
    std::snprintf(b, sizeof(b), "%.5f", v);
    return b;
}

bool approx(float a, float b, float eps) {
    return std::fabs(a - b) <= eps;
}

const CarCatalog& render_catalog(const std::string& game) {
    static CarCatalog c(game);
    return c;
}

}  // namespace

NFSU_TEST(car_render_sh_single_light) {
    // Ein Licht von oben: Auswertung wie im Vertexshader von car.efx ist oben am größten, unten fast 0 (Gegenlicht
    // -0.05 aus 0x541bf0).
    HarmonicCoeffs sh;
    const float white[4] = {1, 1, 1, 1};
    sh_add_light_pair(sh, white, {0, 0, 1});
    float top[4], bottom[4], side[4];
    sh_evaluate(sh, {0, 0, 1}, top);
    sh_evaluate(sh, {0, 0, -1}, bottom);
    sh_evaluate(sh, {1, 0, 0}, side);
    check(top[0] > side[0] && side[0] > bottom[0],
          "SH: oben " + fmt(top[0]) + " > Seite " + fmt(side[0]) + " > unten " + fmt(bottom[0]));
    // Irradianz einer Richtungsquelle nach Ramamoorthi/Hanrahan: E(n = l) ~ pi * 0.282095^2 * 4 ... hier nur die
    // Konstanten des Spiels: c0 = 0.282095 * 0.886227 - 0.247708 * 0.315392 * 2 (für z = 1), Gegenlicht * 0.95.
    const float c0 = (0.282095f * 0.886227f - 0.247708f * 0.315392f * 2.0f) * 0.95f;
    check(approx(sh.c[0][0], c0, 1e-5f), "SH: c0 = " + fmt(sh.c[0][0]) + " (erwartet " + fmt(c0) + ")");
    // yz-Term mit 0.429043 (Eigenheit 0x541806): Licht aus (0, s, s) gibt c6 = 1.092548 * s * s * 0.429043 * 0.95.
    HarmonicCoeffs q;
    const float s = std::sqrt(0.5f);
    sh_add_light_pair(q, white, {0, s, s});
    check(approx(q.c[6][0], 1.092548f * 0.5f * 0.429043f * 0.95f, 1e-5f),
          "SH: yz-Term mit 0.429043 = " + fmt(q.c[6][0]));
    HarmonicCoeffs r;
    sh_add_light_pair(r, white, {s, s, 0});
    check(approx(r.c[4][0], 1.092548f * 0.5f * 0.858086f * 0.95f, 1e-5f),
          "SH: xy-Term mit 0.858086 = " + fmt(r.c[4][0]));
}

NFSU_TEST(car_render_sh_rotation) {
    // Drehung in den Autoraum: Auswerten im Autoraum = Auswerten der Weltnormalen.
    const HarmonicCoeffs world = car_harmonics_world({0.6f, -0.7f, -0.3f}, CarLightingScene::InGame);
    Mat4 car = Mat4::identity();
    const float a = 0.8f;
    car.m[0][0] = std::cos(a);
    car.m[0][1] = std::sin(a);
    car.m[1][0] = -std::sin(a);
    car.m[1][1] = std::cos(a);
    const HarmonicCoeffs local = sh_to_local(world, car);
    float worst = 0;
    for (Vec3 n : {Vec3{1, 0, 0}, Vec3{0, 1, 0}, Vec3{0, 0, 1}, normalize(Vec3{1, 2, -3}), normalize(Vec3{-2, 1, 1})}) {
        const Vec3 nw = {n.x * car.m[0][0] + n.y * car.m[1][0] + n.z * car.m[2][0],
                         n.x * car.m[0][1] + n.y * car.m[1][1] + n.z * car.m[2][1],
                         n.x * car.m[0][2] + n.y * car.m[1][2] + n.z * car.m[2][2]};
        float l[4], w[4];
        sh_evaluate(local, n, l);
        sh_evaluate(world, nw, w);
        for (int ch = 0; ch < 4; ++ch) worst = std::fmax(worst, std::fabs(l[ch] - w[ch]));
    }
    check(worst < 1e-5f, "SH-Drehung: Abweichung " + fmt(worst));
}

NFSU_TEST(car_render_light_rig_constants) {
    // 0x542dc0 nähert e^-x: 1 - f(1) = 0.632.
    check(approx(1.0f - sh_light_falloff(1.0f), 0.63212f, 2e-4f),
          "0x542dc0: 1 - f(1) = " + fmt(1.0f - sh_light_falloff(1.0f)));
    check(approx(sh_light_falloff(0.0f), 1.0f, 1e-6f), "0x542dc0: f(0) = 1");
    // LocalEyePos 0x542c20: immer 2.78 m (Grenzen [0x6b6348] = [0x6b634c] = 2.78), Richtung zum Auge.
    Mat4 car = Mat4::identity();
    car.m[3][0] = 10;
    car.m[3][1] = 5;
    const Vec3 near_eye = local_eye_position(car, {11, 5, 0});
    const Vec3 far_eye = local_eye_position(car, {10, 105, 0});
    check(approx(near_eye.x, 2.78f, 1e-5f) && approx(far_eye.y, 2.78f, 1e-5f),
          "LocalEyePos: nah (" + fmt(near_eye.x) + ") und fern (" + fmt(far_eye.y) + ") auf 2.78 m");
    // Studiolicht 1 im Rennen (Azimut 40, Höhe 30): Richtung im Lichtrahmen (cos 30 cos 220, cos 30 sin 220, sin 30).
    const Vec3 d = studio_light_direction(studio_lights(CarLightingScene::InGame)[0]);
    check(approx(d.x, -0.66341f, 2e-4f) && approx(d.y, -0.55667f, 2e-4f) && approx(d.z, 0.5f, 2e-4f),
          "Studiolicht 1: (" + fmt(d.x) + ", " + fmt(d.y) + ", " + fmt(d.z) + ")");
    // Lichtrahmen: Kamera blickt nach +x, Licht "nach vorn" (1, 0, 0) liegt in der Welt bei +x, "links" (0, 1, 0) bei
    // +y, "oben" (0, 0, 1) bei +z.
    const Vec3 fwd = light_frame_to_world({1, 0, 0}, {1, 0, 0});
    const Vec3 left = light_frame_to_world({0, 1, 0}, {1, 0, 0});
    const Vec3 up = light_frame_to_world({0, 0, 1}, {1, 0, 0});
    check(approx(fwd.x, 1, 1e-5f) && approx(left.y, 1, 1e-5f) && approx(up.z, 1, 1e-5f),
          "Lichtrahmen 0x78ea30 (-y, -z, x)");
    // Helligkeitskanal auf 0.8 normiert (0x541fc0 mit [0x6f3e0c]).
    const HarmonicCoeffs sh = car_harmonics_world({1, 0, 0}, CarLightingScene::FrontEnd);
    float n2 = 0;
    for (int k = 0; k < 10; ++k) n2 += sh.c[k][3] * sh.c[k][3];
    check(approx(std::sqrt(n2), 0.8f, 1e-5f), "Helligkeitskanal: Norm " + fmt(std::sqrt(n2)));
}

NFSU_TEST_DATA(car_render_material_constants) {
    // 0x40fae0 aus den Rohbytes eines Materials nachgerechnet (CHROME aus GLOBALB 0x135200).
    const ChunkFile globalb = ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN"));
    const std::vector<Chunk> chunks = globalb.top_level();
    const ByteView* raw = nullptr;
    for (const Chunk& c : chunks)
        if (c.id == 0x135200 && c.payload.size >= 0xa0 && c.payload.read<uint32_t>(0xc) == string_hash("CHROME"))
            raw = &c.payload;
    check(raw != nullptr, "CHROME im Material-Chunk");
    if (!raw) return;
    const auto f = [&](size_t o) { return raw->read<float>(o); };
    CarMaterial m;
    for (const CarMaterial& x : load_materials(globalb))
        if (x.name == "CHROME") m = x;
    const CarMaterialConstants c = car_material_constants(&m);
    check(approx(c.diffuse_min[0], f(0x34) * f(0x30), 1e-6f) && approx(c.diffuse_min[3], f(0x50), 1e-6f),
          "DiffuseMin = rgb(+0x34) * (+0x30), w = +0x50");
    check(approx(c.diffuse_range[3], f(0x54) - f(0x50), 1e-6f), "DiffuseRange.w = +0x54 - +0x50");
    check(approx(c.envmap_min[1], f(0x88) * f(0x80) * 0.5f, 1e-6f) &&
              approx(c.envmap_range[2], f(0x9c) * f(0x90) * 0.5f - f(0x8c) * f(0x80) * 0.5f, 1e-6f),
          "EnvmapMin/Range mit Faktor 0.5 ([0x6cc7dc])");
    check(approx(c.specular_power, 1.1f * f(0x58), 1e-5f) && approx(c.envmap_power, f(0x7c), 1e-6f),
          "SpecularPower = 1.1 * (+0x58), EnvmapPower = +0x7c");
    check(c.specular_min[3] == 0 && c.envmap_min[3] == 0, "w der übrigen Konstanten 0");
    // Flag-Regel: ohne Cubemap Envmap 0; ohne 0x80 (mit 0x100 und Cubemap) Diffus und Glanz 0.
    const CarMaterialConstants no_cube = gate_car_material(c, 0x4180, false);
    const CarMaterialConstants no_car = gate_car_material(c, 0x4100, true);
    check(no_cube.envmap_min[0] == 0 && no_cube.diffuse_min[3] == c.diffuse_min[3], "0x40fae0: ohne Cubemap Envmap 0");
    check(no_car.diffuse_min[3] == 0 && no_car.envmap_min[1] == c.envmap_min[1], "0x40fae0: ohne Flag 0x80 Diffus 0");
}

NFSU_TEST_DATA(car_render_skin) {
    // Lackhaut: Grundfarbe mit GLOSS als Alpha, Türlinie über ihre Maske.
    const CarAssembly a = assemble_car(render_catalog(game_dir), "RX7");
    const TextureImage* skin = nullptr;
    for (const TextureImage& t : a.textures)
        if (t.hash == string_hash("RX7_SKIN1_GLOSS_L1_COLOR05")) skin = &t;
    check(skin && skin->width == 512 && skin->format == PixelFormat::A8R8G8B8, "RX7-Lackhaut 512x512 ARGB");
    if (!skin) return;
    size_t paint = 0, other = 0;
    for (size_t i = 0; i < size_t(skin->width) * skin->height; ++i) {
        const uint8_t* p = &skin->pixels[i * 4];
        if (p[0] == 15 && p[1] == 15 && p[2] == 141 && p[3] == 128)
            ++paint;
        else
            ++other;
    }
    check(paint > 0 && other > 0, "Lackhaut: " + std::to_string(paint) + " Lackpixel (141, 15, 15, GLOSS 128), " +
                                      std::to_string(other) + " aus der Türlinie");
    check(car_paint_argb(141, 15, 15, 128) == 0x808d0f0fu, "car_paint_argb: GLOSS ins Alpha, RED nach R");
}

NFSU_TEST(car_render_reflection_face_cycle) {
    // Original table 0x702ac0 / counts 0x702ab0: 0 off, 1 one face per frame, 2 three faces from a 4-row cycle,
    // 3 all six faces every frame.
    using Env = CarEnvironment;
    check(Env::face_mask(0, 0) == 0 && Env::face_mask(0, 7) == 0, "reflection off draws no face");
    const uint32_t cycle1[6] = {1u << 0, 1u << 1, 1u << 2, 1u << 3, 1u << 4, 1u << 5};
    const uint32_t cycle2[4] = {(1u << 0) | (1u << 1) | (1u << 4), (1u << 0) | (1u << 2) | (1u << 4),
                                (1u << 0) | (1u << 3) | (1u << 4), (1u << 0) | (1u << 4) | (1u << 5)};
    for (uint32_t frame = 0; frame < 12; ++frame) {
        check(Env::face_mask(1, frame) == cycle1[frame % 6], "level 1 cycles one face per frame");
        check(Env::face_mask(2, frame) == cycle2[frame % 4], "level 2 cycles three faces from four rows");
        check(Env::face_mask(3, frame) == 0x3f, "level 3 updates all six faces");
    }
}

NFSU_TEST(car_render_cube_faces) {
    // Jede Seite der Cubemap zeigt genau die Richtung, die texCUBE mit demselben Vektor im Ansichtsraum liest
    // (D3D-Regeln: +X sc = -z, tc = -y; -X sc = z; +Y sc = x, tc = z; -Y tc = -z; +Z sc = x; -Z sc = -x).
    // Herkunft der Seitenwahl: Tabelle "Cube Map Texture Selection" der OpenGL-Spezifikation, Direct3D 9 ordnet die
    // Seiten gleich zu. Allgemeines Grafikwissen, nicht aus Caliko06.
    const Mat4 view = Mat4::look_at({3, 4, 1}, {10, -2, 0}, {0, 0, 1});
    const Mat4 proj = CarEnvironment::face_projection();
    const Vec3 eye = {3, 4, 1};
    size_t bad = 0;
    const Vec3 dirs[] = {{1, 0.2f, -0.3f},  {-1, 0.4f, 0.1f}, {0.1f, 1, 0.3f},
                         {0.3f, -1, -0.2f}, {0.2f, 0.1f, 1},  {-0.4f, 0.3f, -1}};
    for (const Vec3& v : dirs) {
        const float ax = std::fabs(v.x), ay = std::fabs(v.y), az = std::fabs(v.z);
        int face;
        float sc, tc, ma;
        if (ax >= ay && ax >= az) {
            face = v.x > 0 ? 0 : 1;
            ma = ax;
            sc = v.x > 0 ? -v.z : v.z;
            tc = -v.y;
        } else if (ay >= az) {
            face = v.y > 0 ? 2 : 3;
            ma = ay;
            sc = v.x;
            tc = v.y > 0 ? v.z : -v.z;
        } else {
            face = v.z > 0 ? 4 : 5;
            ma = az;
            sc = v.z > 0 ? v.x : -v.x;
            tc = -v.y;
        }
        // Weltrichtung zu v (Ansichtsraum): w = v * R^T.
        const Vec3 w = {v.x * view.m[0][0] + v.y * view.m[0][1] + v.z * view.m[0][2],
                        v.x * view.m[1][0] + v.y * view.m[1][1] + v.z * view.m[1][2],
                        v.x * view.m[2][0] + v.y * view.m[2][1] + v.z * view.m[2][2]};
        const Mat4 fv = CarEnvironment::face_view(face, eye, view) * proj;
        const Vec3 p = eye + w * 10.0f;
        const float cx = p.x * fv.m[0][0] + p.y * fv.m[1][0] + p.z * fv.m[2][0] + fv.m[3][0];
        const float cy = p.x * fv.m[0][1] + p.y * fv.m[1][1] + p.z * fv.m[2][1] + fv.m[3][1];
        const float cw = p.x * fv.m[0][3] + p.y * fv.m[1][3] + p.z * fv.m[2][3] + fv.m[3][3];
        const float u = (cx / cw + 1) * 0.5f, t = (1 - cy / cw) * 0.5f;
        if (!approx(u, (sc / ma + 1) * 0.5f, 1e-4f) || !approx(t, (tc / ma + 1) * 0.5f, 1e-4f)) ++bad;
    }
    check(bad == 0, "Cubemap-Seiten passen zu texCUBE im Ansichtsraum (" + std::to_string(bad) + " falsch)");
}

// Bestand: Netzflags aller Auto-Solids (Mesh_FixupGroups 0x40c890 wählt den Effekt danach: 0x01 worldbone,
// 0x40 worldreflect, 0x80 car.efx, sonst world.efx). Ausgabe nur mit NFSU_CAR_CENSUS=1.
NFSU_TEST(car_render_mesh_flag_census) {
    if (!std::getenv("NFSU_CAR_CENSUS")) return;
    std::map<uint32_t, std::set<std::string>> by_flags;
    std::map<uint32_t, size_t> counts;
    for (const char* dir : {"RX7", "SKYLINE", "GOLF", "TAXI", "CIVIC", "WHEELS", "PLATES", "BRAKES"}) {
        const std::string path = path_join(path_join(path_join(game_dir, "Cars"), dir), "GEOMETRY.BIN");
        if (!file_exists(path)) continue;
        for (const Solid& s : load_solids(ChunkFile::load(path))) {
            ++counts[s.mesh_flags];
            auto& names = by_flags[s.mesh_flags];
            if (names.size() < 12) names.insert(s.name);
        }
    }
    for (const auto& kv : by_flags) {
        std::printf("  Flags 0x%08x: %zu Solids, z. B.", kv.first, counts[kv.first]);
        for (const std::string& n : kv.second) std::printf(" %s", n.c_str());
        std::printf("\n");
    }
    for (const char* dir : {"RX7", "SKYLINE", "GOLF"}) {
        const ChunkFile pack = ChunkFile::load(path_join(path_join(path_join(game_dir, "Cars"), dir), "TEXTURES.BIN"));
        const auto alpha = load_texture_alpha(pack);
        for (const TextureImage& t : load_texture_packs(pack)) {
            if (t.name.find("DOORLINE") == std::string::npos && t.name.find("SHADOW") == std::string::npos &&
                t.name.find("SKIN") == std::string::npos && t.name.find("HOOD") == std::string::npos)
                continue;
            const auto it = alpha.find(t.hash);
            std::printf("  %s %ux%u Format %d Blend %d Nutzung %d\n", t.name.c_str(), t.width, t.height,
                        static_cast<int>(t.format), it != alpha.end() ? it->second.blend : -1,
                        it != alpha.end() ? it->second.usage : -1);
        }
    }
    const CarPartDatabase db = CarPartDatabase::load(ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN")));
    for (const char* paint : {"GLOSS_L1_COLOR05", "GLOSS_L1_COLOR03", "METAL_L2_COLOR01", "PEARL1_PAINT"}) {
        const CarPart* p = db.find_by_name(CarSlot::BasePaint, paint);
        if (p)
            std::printf("  Lack %s: RED %u GREEN %u BLUE %u GLOSS %u\n", paint, p->attribute_or(car_attr::Red, 999),
                        p->attribute_or(car_attr::Green, 999), p->attribute_or(car_attr::Blue, 999),
                        p->attribute_or(string_hash("GLOSS"), 999));
    }
    for (const CarTypeInfo& c : load_car_types(ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN"))))
        if (c.name == "RX7")
            for (const CarWheel& w : c.wheels)
                std::printf("  RX7 Rad: Nabe (%.3f %.3f %.3f) Radius %.3f Breite %.3f Spur %.3f\n", w.hub.x, w.hub.y,
                            w.hub.z, w.radius, w.width, w.track);
    check(true, "Bestand ausgegeben");
}

namespace {

// The shadow in a picture: how wide it is and how dark its darkest pixel is.
struct ShadowLook {
    int width = 0;     // px
    int darkness = 0;  // 255 minus the green of the darkest pixel
};

ShadowLook measure_shadow(const std::vector<uint8_t>& bgra, int width) {
    constexpr int kVisible = 3;  // of 255
    ShadowLook look;
    int left = width, right = -1;
    for (size_t i = 0; i * 4 < bgra.size(); ++i) {
        const int dark = 255 - bgra[i * 4 + 1];
        look.darkness = std::max(look.darkness, dark);
        if (dark < kVisible) continue;
        left = std::min(left, static_cast<int>(i) % width);
        right = std::max(right, static_cast<int>(i) % width);
    }
    look.width = std::max(0, right - left + 1);
    return look;
}

}  // namespace

NFSU_TEST_DATA(car_render_shadow_height) {
    // Render 0x56ee20: size times 0.75 h + 1, alpha up.z * (1 - h) * 0x72, h = 1 at 3 m above the ground.
    set_background_mode();
    constexpr bool kShown = false;
    Window window("nfsu test car shadow", 640, 480, kShown);
    Device device(window.handle(), window.width(), window.height());
    TextureCache textures(device.get());
    const CarCatalog& catalog = render_catalog(game_dir);
    catalog.upload_textures(textures);
    // Without its pieces the car is only its shadow, the box of the car stays.
    CarAssembly assembly = assemble_car(catalog, "RX7");
    assembly.pieces.clear();
    const CarModel car(device.get(), textures, assembly);

    const FlatGround ground;
    CarScene scene;
    scene.ground = &ground;
    scene.shadow = 1;  // the blob of 0x56ee20; level 2 adds the SHADOWRAMP outline on top
    scene.view = Mat4::look_at({0, 0, 60.0f}, {0, 0, 0}, {0, 1, 0});
    scene.projection = Mat4::perspective(0.15f, 640.0f / 480.0f, 1.0f, 100.0f);
    auto shadow_at = [&](float height) {
        CarPose pose;
        pose.body.m[3][2] = car.ground_offset() + height;
        nfsu::test::begin_frame_when_ready(window, device, 0xffffffff);
        car.draw(device.get(), textures, scene, pose);
        device.end_frame();
        std::vector<uint8_t> bgra;
        check(device.read_back_buffer(bgra), "picture read back");
        return measure_shadow(bgra, window.width());
    };

    const ShadowLook ground_look = shadow_at(0), springs = shadow_at(0.01f), jump = shadow_at(1.0f),
                     gone = shadow_at(3.0f);
    const std::string found = "width " + std::to_string(ground_look.width) + " -> " + std::to_string(jump.width) +
                              " px, darkness " + std::to_string(ground_look.darkness) + " -> " +
                              std::to_string(jump.darkness);
    check(ground_look.width > 100 && ground_look.darkness > 50, "a car on the ground has a shadow: " + found);
    check(springs.width == ground_look.width && springs.darkness == ground_look.darkness,
          "the travel of the springs changes nothing");
    check(approx(float(jump.width) / float(ground_look.width), 1.25f, 0.03f), "1 m up: a quarter larger, " + found);
    check(approx(float(jump.darkness) / float(ground_look.darkness), 2.0f / 3.0f, 0.03f),
          "1 m up: a third paler, " + found);
    check(gone.darkness == 0, "3 m up: no shadow");
}
