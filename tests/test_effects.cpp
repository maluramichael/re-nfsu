// Paket effects: Rechnungen gegen Werte aus dem Dekompilat und dem Speicherabbild, Daten aus
// Global/GLOBALB.BUN. Erwartungswerte von Hand aus den Formeln von 0x40cd40, 0x402d30, 0x403a60, 0x404110,
// 0x4286a0, 0x5443f0 gerechnet (Rechnung im Kommentar).
#include "platform/os.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>

#include "assets/chunk.h"
#include "assets/texture_pack.h"
#include "check.h"
#include "core/file.h"
#include "core/hash.h"
#include "fx/car_effects.h"
#include "fx/filter_quad.h"
#include "fx/lamp_flares.h"
#include "fx/particle_defs.h"
#include "fx/particle_system.h"
#include "fx/speed_blur.h"
#include "fx/world_emitters.h"
#include "physics/car_info.h"
#include "physics/ground.h"
#include "physics/vehicle.h"
#include "shader_code.h"
#include "shaders/filter_ps.h"
#include "shaders/filter_vs.h"
#include "shaders/particle_ps.h"
#include "shaders/particle_vs.h"

using nfsu::test::check;
using namespace nfsu;
using namespace nfsu::fx;

namespace {

bool near_eq(float a, float b, float eps = 1e-5f) {
    return std::fabs(a - b) <= eps;
}

std::vector<ParticleEmitterDef> load_defs(const std::string& game_dir) {
    return load_particle_defs(ChunkFile::load(path_join(path_join(game_dir, "Global"), "GLOBALB.BUN")));
}

const ParticleEmitterDef* find_def(const std::vector<ParticleEmitterDef>& defs, const std::string& name) {
    for (const auto& d : defs)
        if (d.name == name) return &d;
    return nullptr;
}

}  // namespace

NFSU_TEST(effects_shader_bytecode) {
    check(test::is_vertex_shader(g_filter_vs) && test::is_vertex_shader(g_particle_vs),
          "filter.vs/particle.vs: vs_2_0 bzw. GLSL");
    check(test::is_pixel_shader(g_filter_ps) && test::is_pixel_shader(g_particle_ps),
          "filter.ps/particle.ps: ps_2_0 bzw. GLSL");
}

NFSU_TEST(effects_speed_blur_formula) {
    // Konstanten wie im Abbild: 0x702a38 = 25, 125, 0.65, 0.00625, 0.2, 0.1; 0x6cccf8 = 1.1 (double).
    check(speed_blur_const::kSpeedStart == 25.0f && speed_blur_const::kSpeedFull == 125.0f, "Rampe 25..125");
    check(near_eq(speed_blur_const::kMaxStrength, 0.65f) && near_eq(speed_blur_const::kStreakPerTap, 0.00625f),
          "Deckel 0.65, Streifen 0.00625");

    // Unter 25 m/s: nichts.
    check(!evaluate_speed_blur({0, 0, 20}, 20, 0).active, "20 m/s: keine Unschärfe");

    // 60 m/s geradeaus (Ansichtsraum z): t = (60-25)/100 = 0.35, s = 0.00625 * 0.35 = 0.0021875,
    // v = (a+c, b+c, a-c, b-c) = (1, 1, -1, -1), mal s * 1.2 = 0.002625; zweiter Durchgang * 4;
    // w = min(1.5 * 0.35, 1) = 0.525 -> 0.525 * 255 = 133.875 -> 133 (abgeschnitten).
    const SpeedBlurFrame f = evaluate_speed_blur({0, 0, 60}, 60, 0);
    check(f.active && near_eq(f.strength, 0.35f), "60 m/s: t = 0.35");
    check(near_eq(f.pass1[0], 0.002625f) && near_eq(f.pass1[1], 0.002625f) && near_eq(f.pass1[2], -0.002625f) &&
              near_eq(f.pass1[3], -0.002625f),
          "60 m/s: Verschiebungen 0.002625");
    check(near_eq(f.pass2[0], 0.0105f), "zweiter Durchgang mal 4");
    check(f.blend == 133, "60 m/s: BLENDFACTOR 133, ist " + std::to_string(f.blend));

    // 200 m/s: t = 0.65 (Deckel), w = 0.975 -> 248.6 -> 248.
    const SpeedBlurFrame g = evaluate_speed_blur({0, 0, 200}, 200, 0);
    check(near_eq(g.strength, 0.65f) && g.blend == 248, "200 m/s: t 0.65, BLENDFACTOR 248");

    // Sonderkamera: n läuft je Bild +0.2 hoch, nach 5 Bildern 1.0; im Stand t = 1.1 n -> 0.65.
    float n = 0;
    for (int i = 0; i < 5; ++i) n = step_special_ramp(n, true);
    check(near_eq(n, 1.0f, 1e-4f), "Sonderkamera: n nach 5 Bildern 1");
    check(near_eq(step_special_ramp(n, true), n), "n bleibt bei 1 (|n - 1| < 1/255)");
    check(near_eq(evaluate_speed_blur({}, 0, n).strength, 0.65f), "Sonderkamera im Stand: t = 0.65");
    check(near_eq(step_special_ramp(1.0f, false), 0.9f), "ohne Sonderkamera: -0.1 je Bild");

    // Zustand über Bilder: Auge fährt 1 m in 1/60 s = 60 m/s.
    SpeedBlur blur;
    const Mat4 view = Mat4::look_at({0, 0, 1}, {10, 0, 1}, {0, 0, 1});
    blur.update({0, 0, 1}, view, 1.0f / 60);
    const SpeedBlurFrame s = blur.update({1, 0, 1}, view, 1.0f / 60);
    check(near_eq(s.speed, 60.0f, 1e-2f) && s.active, "Augengeschwindigkeit aus der Positionsänderung");
    check(near_eq(s.pass1[0], 0.002625f, 1e-5f), "vorwärts: c = 1 im Ansichtsraum");
}

// Split screen: the point that stays still lies at the moved horizon.
NFSU_TEST(effects_speed_blur_centre) {
    SpeedBlurFrame f = evaluate_speed_blur({0, 0, 60}, 60, 0);
    move_blur_centre(f, 0.5f);
    for (const std::array<float, 4>& pass : {f.pass1, f.pass2}) {
        check(near_eq(pass[1] * 0.75f + pass[3] * 0.25f, 0), "no shift a quarter from the top");
        check(near_eq(pass[0] + pass[2], 0), "sideways it stays in the middle");
    }
    check(near_eq(f.pass1[1] - f.pass1[3], 0.00525f), "as strong as before");
}

// Own stabilisation (SpeedBlur::update), not in the original: bumps, cuts and a jittering dt.
NFSU_TEST(effects_speed_blur_smoothing) {
    const Mat4 view = Mat4::look_at({0, 0, 1}, {10, 0, 1}, {0, 0, 1});
    SpeedBlur blur;
    blur.update({0, 0, 1}, view, 1.0f / 60);
    const SpeedBlurFrame s = blur.update({1, 0, 1}, view, 1.0f / 60);

    // Ein einzelner Höhenstoß (Kamera auf Bodenwelle) darf den Streifen nicht sofort mitreißen.
    const SpeedBlurFrame bump = blur.update({2, 1, 1}, view, 1.0f / 60);
    check(bump.speed > s.speed && bump.speed < 70.0f,
          "Bodenwelle: Geschwindigkeit geglättet, ist " + std::to_string(bump.speed));
    blur.cut();
    const SpeedBlurFrame cut = blur.update({10, 1, 1}, view, 1.0f / 60);
    check(!cut.active && cut.speed == 0.0f, "nach Kameraschnitt ein Bild ohne Unschärfe");
    const SpeedBlurFrame resumed = blur.update({11, 1, 1}, view, 1.0f / 60);
    check(resumed.active && near_eq(resumed.speed, 60.0f, 1e-1f), "erster Messwert nach dem Schnitt");

    // Wechselnder dt und Zittern der Augenhöhe: die Stärke ändert sich nur gebremst.
    SpeedBlur jitter;
    jitter.update({0, 0, 1}, view, 1.0f / 60);
    SpeedBlurFrame previous = jitter.update({1, 0, 1}, view, 1.0f / 60);
    float worst = 0;
    Vec3 eye{1, 0, 1};
    for (int i = 0; i < 60; ++i) {
        const float dt = i % 2 ? 1.0f / 60 : 1.0f / 30;
        eye.x += 1;
        eye.y = i % 2 ? 0.15f : -0.15f;
        const SpeedBlurFrame next = jitter.update(eye, view, dt);
        worst = (std::max)(worst, std::fabs(next.strength - previous.strength));
        previous = next;
    }
    check(worst < 0.15f, "Streifenstärke bei zitterndem dt begrenzt, größter Sprung " + std::to_string(worst));
}

NFSU_TEST(effects_filter_quads) {
    // Tabelle 0x7024b8 = 0.25, -0.5, -0.5 | 0.25, 0.5, -0.5 | 0.25, -0.5, 0.5 | 0.25, 0.5, 0.5 (Abbild).
    check(kDownsampleTaps[1].weight == 0.25f && kDownsampleTaps[1].dx == 0.5f && kDownsampleTaps[1].dy == -0.5f,
          "Abgriff 1 der Verkleinerung");
    const FilterQuad d = downsample_quad(800, 600);
    check(near_eq(d[0].uv[0][0], -0.5f / 800) && near_eq(d[0].uv[0][1], -0.5f / 600), "Abgriff 0 oben links");
    check(near_eq(d[2].uv[3][0], 1 + 0.5f / 800) && near_eq(d[2].uv[3][1], 1 + 0.5f / 600), "Abgriff 3 unten rechts");
    check(d[1].x == 1 && d[1].y == 1 && d[3].x == -1 && d[3].y == -1, "Ecken im Clipraum wie im Spiel");
    const FilterQuad s = streak_quad({0.01f, 0.02f, -0.01f, -0.02f});
    // Abgriff 3: oben links (-3 v0, -3 v1), unten rechts (1 - 3 v2, 1 - 3 v3)
    check(near_eq(s[0].uv[3][0], -0.03f) && near_eq(s[0].uv[3][1], -0.06f), "Streifen Abgriff 3 oben links");
    check(near_eq(s[2].uv[3][0], 1.03f) && near_eq(s[2].uv[3][1], 1.06f), "Streifen Abgriff 3 unten rechts");
    check(s[0].uv[0][0] == 0 && s[2].uv[0][1] == 1, "Abgriff 0 unverschoben");
}

NFSU_TEST_DATA(effects_particle_defs) {
    const auto defs = load_defs(game_dir);
    check(defs.size() == 90, "GLOBALB: 90 Partikel-Definitionen (Chunk 0x35021), ist " + std::to_string(defs.size()));
    bool keys_ok = true;
    for (const auto& d : defs)
        keys_ok = keys_ok && d.key == string_hash(d.name) && d.texture_hash == string_hash(d.texture_name);
    check(keys_ok, "Schlüssel +0x08 = bStringHash(Name), +0x0c = bStringHash(Texturname)");

    const ParticleEmitterDef* smoke = find_def(defs, "XETT_RoadSk_SmkA");
    check(smoke != nullptr, "XETT_RoadSk_SmkA vorhanden");
    if (!smoke) return;
    check(smoke->group == "XETT_ROAD_SK" && smoke->texture_name == "SMOKE_CS", "Reifenqualm: Gruppe und Textur");
    check(smoke->rate == 1 && smoke->life == 4 && near_eq(smoke->life_var, 0.3f), "Reifenqualm: Rate 1, Leben 4 +-0.3");
    check(near_eq(smoke->speed, 0.5f) && near_eq(smoke->gravity, -0.1f) && near_eq(smoke->drag, 0.2f),
          "Reifenqualm: Tempo 0.5, steigt (-0.1), Widerstand 0.2");
    // Kurven gehen durch die erste und letzte Stütze: Farbe (150,150,175,0) -> (130,130,175,0), Größe 0.2 -> 7.
    const auto c0 = evaluate_curve(smoke->color_curve, 0), c1 = evaluate_curve(smoke->color_curve, 1);
    check(near_eq(c0[0], smoke->color_keys[0], 1e-3f) && near_eq(c0[2], 175, 1e-3f), "Farbkurve bei t = 0");
    check(near_eq(c1[0], smoke->color_keys[12], 0.05f) && near_eq(c1[3], smoke->color_keys[15], 0.05f),
          "Farbkurve bei t = 1 = letzte Stütze");
    check(near_eq(evaluate_curve(smoke->size_curve, 0)[0], 0.2f, 1e-4f) &&
              near_eq(evaluate_curve(smoke->size_curve, 1)[0], 7.0f, 0.01f),
          "Größenkurve 0.2 -> 7 m");

    const ParticleEmitterDef* spray = find_def(defs, "XETT_RoadSDr_SprayA");
    check(spray && spray->key == 0xccf7bd61u, "nie gezeichnete Definition (0x4041f0) hat den Schlüssel 0xccf7bd61");

    const ParticleEmitterDef* nos = find_def(defs, "XES_NOS_FlameA");
    check(nos && nos->group == "CARFX_NITRO" && nos->follow_owner == 1 && nos->position_kind == 10,
          "Nitroflamme: Gruppe CARFX_NITRO, folgt dem Auto, Position 10");
}

NFSU_TEST_DATA(effects_particle_emission) {
    const auto defs = load_defs(game_dir);
    const ParticleEmitterDef* smoke = find_def(defs, "XETT_RoadSk_SmkA");
    if (!smoke) return check(false, "XETT_RoadSk_SmkA fehlt");

    // Zufall wie 0x402dbb..0x402dd0: x ^= x<<17; x ^= x>>13; x ^= x<<5.
    // 1 -> 0x20001 -> ^ (>>13) 0x20011 -> ^ (<<5) 0x420231
    check(ParticleSystem::next_random(1) == 0x420231u, "Xorshift 17/13/5 von 1 = 0x420231");

    ParticleSystem sys;
    sys.set_viewers({{0, 0, 0}});
    Emitter e;
    e.def = smoke;
    // Autoeffekt Stärke 1 bei Rate 1: Abstand anfangs 0 -> Partikel, Abstand 1/1 = 1, Rest 1 >= 1 -> zweiter.
    sys.emit(e, -1.0f, 1);
    check(sys.particle_count() == 2, "Stärke 1, Rate 1: zwei Partikel, ist " + std::to_string(sys.particle_count()));
    check(e.accumulator == 0, "Autoeffekt: Restzeit danach 0 (0x4039e7)");
    sys.emit(e, -0.5f, 1);
    check(sys.particle_count() == 3, "Stärke 0.5: ein Partikel");
    check(sys.group_count() == 1, "gleicher Emitter und Träger: eine Gruppe");
    sys.emit(e, -0.5f, 2);
    check(sys.group_count() == 2, "anderer Träger: neue Gruppe (0x402ea2..0x402ead)");

    // Außer Reichweite (+0x80 = 200 m): nichts.
    Emitter distant = e;
    distant.group = -1;
    distant.transform.m[3][0] = 500;
    sys.emit(distant, -1.0f, 1);
    check(sys.particle_count() == 4, "außer Reichweite kein Partikel");

    // Weltemitter mit Zeit: 10 Partikel je Sekunde bei Rate 10.
    ParticleSystem world;
    world.set_viewers({{0, 0, 0}});
    ParticleEmitterDef ten = *smoke;
    ten.rate = 10;
    ten.rate_var = 0;
    Emitter we;
    we.def = &ten;
    for (int i = 0; i < 60; ++i) world.emit(we, 1.0f / 60, 0);
    check(world.particle_count() == 10 || world.particle_count() == 11,
          "Zeitbetrieb: 10/s, ist " + std::to_string(world.particle_count()));

    // Bewegung: Qualm steigt (Schwerkraft -0.1), Leben in 1/1024 s: 4 s * 0.7..1 -> nach 4.1 s alles weg.
    // Alter t = 1 - Leben / Leben der Definition (0x404410): wer kürzer lebt (2.8..4 s), beginnt schon bei t > 0
    // und ist sofort sichtbar; ein Partikel mit vollem Leben hat t = 0 und Alpha 0 (0x40464f überspringt ihn).
    check(std::fabs(evaluate_curve(smoke->color_curve, 0)[3]) < 1e-3f, "t = 0: Alpha-Stütze 0");
    for (int i = 0; i < 60; ++i) sys.update(1.0f / 60);
    const auto after = sys.build({1, 0, 0}, {0, 0, 1});
    check(!after.empty() && !after[0].vertices.empty(), "nach 1 s sichtbar");
    if (!after.empty() && !after[0].vertices.empty()) {
        const ParticleVertex& v = after[0].vertices[0];
        check((v.color >> 24) > 0 && (v.color >> 24) <= 127, "Alpha halbiert (höchstens 127)");
        const float zmid = (after[0].vertices[0].z + after[0].vertices[2].z) * 0.5f;
        check(zmid > 0, "Qualm über dem Ausstoßort");
    }
    for (int i = 0; i < 250; ++i) sys.update(1.0f / 60);
    check(sys.particle_count() == 0, "nach über 4 s alle Partikel tot, ist " + std::to_string(sys.particle_count()));
    check(sys.group_count() == 0, "leere Gruppen werden frei");
}

NFSU_TEST_DATA(effects_car_skid_smoke) {
    // Anlauf 0x4287..: 0.15/0.7/2/4 s -> 0, 0.25, 0.5, 0.75, 1.
    check(skid_ramp(0.1f) == 0 && skid_ramp(0.5f) == 0.25f && skid_ramp(1.0f) == 0.5f && skid_ramp(3.0f) == 0.75f &&
              skid_ramp(5.0f) == 1.0f,
          "Qualm-Anlauf");
    check(std::string(kSurfaceEffects[surface::Road].name) == "ROAD" &&
              std::string(kSurfaceEffects[surface::Road].rows[2].group) == "XETT_ROAD_SK" &&
              kSurfaceEffects[surface::Road].rows[2].min == 5 && kSurfaceEffects[surface::Road].rows[2].max == 40,
          "Tabelle 0x6ef2d0: ROAD Qualm XETT_ROAD_SK 5..40");
    check(std::string(car_fx_name(CarFx::Nitro)) == "CARFX_NITRO", "Namen 0x6f1bc8");

    const auto defs = load_defs(game_dir);
    ParticleSystem sys;
    sys.set_viewers({{0, 0, 0}});
    CarEffects fx(defs, sys);
    CarFxInput car;
    car.id = 1;
    for (int i = 0; i < 4; ++i) {
        car.wheels[size_t(i)].grounded = true;
        car.wheels[size_t(i)].slip_x = 30;  // (30 - 5) / 35 = 0.714
        car.wheels[size_t(i)].centre = {float(i), 0, 0};
    }
    for (int i = 0; i < 60; ++i) fx.update(car, 1.0f / 60);  // 1 s rutschen -> Anlauf 0.5
    check(near_eq(fx.skid_level(1, 0), (25.0f / 35.0f) * 0.5f, 1e-4f),
          "Qualmstärke nach 1 s = 0.714 * 0.5, ist " + std::to_string(fx.skid_level(1, 0)));
    check(sys.particle_count() > 100, "Reifenqualm erzeugt Partikel, ist " + std::to_string(sys.particle_count()));

    // Kein Schlupf: Rutschzeit 0, kein neuer Qualm.
    ParticleSystem quiet;
    quiet.set_viewers({{0, 0, 0}});
    CarEffects calm(defs, quiet);
    CarFxInput rolling = car;
    for (auto& w : rolling.wheels) w.slip_x = 2;
    for (int i = 0; i < 60; ++i) calm.update(rolling, 1.0f / 60);
    check(quiet.particle_count() == 0, "Schlupf unter 5: kein Qualm");
}

namespace {

Vec3 emitter_position(const Emitter& e) {
    return {e.transform.m[3][0], e.transform.m[3][1], e.transform.m[3][2]};
}

const Emitter* find_emitter(const WorldEmitters& world, const std::string& name) {
    for (const Emitter& e : world.emitters())
        if (e.def->name == name) return &e;
    return nullptr;
}

ChunkFile track_1001(const std::string& game_dir) {
    return ChunkFile::load(path_join(path_join(game_dir, "Tracks"), "TRACKB1001.lzc"));
}

// Four wheels like a car at the origin, all on the ground: VL, VR, HR, HL.
CarFxInput standing_car() {
    CarFxInput car;
    car.id = 1;
    const Vec3 centres[4] = {{1.2f, 0.7f, 0}, {1.2f, -0.7f, 0}, {-1.2f, -0.7f, 0}, {-1.2f, 0.7f, 0}};
    for (size_t i = 0; i < 4; ++i) {
        car.wheels[i].grounded = true;
        car.wheels[i].centre = centres[i];
    }
    return car;
}

}  // namespace

NFSU_TEST_DATA(effects_nitrous_blowoff) {
    const auto defs = load_defs(game_dir);
    const auto with_group = [&](CarFx kind) {
        return std::count_if(defs.begin(), defs.end(),
                             [&](const ParticleEmitterDef& d) { return d.group == car_fx_name(kind); });
    };
    check(with_group(CarFx::NosBlowoff) == 2, "two emitters blow off nitrous, left and right");
    check(with_group(CarFx::ExhaustSmoke) == 0 && with_group(CarFx::ExhaustBlowoff) == 0,
          "the game has no data for the two exhaust kinds");

    // The car has no exhaust markers, so the nitrous flame adds no particles of its own.
    const auto particles_after_one_second = [&](bool nitro, bool before_start) {
        ParticleSystem sys;
        sys.set_viewers({{0, 0, 0}});
        CarEffects fx(defs, sys);
        CarFxInput car = standing_car();
        car.nitro = nitro;
        car.before_start = before_start;
        for (int i = 0; i < 60; ++i) fx.update(car, 1.0f / 60);
        return sys.particle_count();
    };
    check(particles_after_one_second(true, true) > 0, "nitrous before the start blows off");
    check(particles_after_one_second(false, true) == 0, "no nitrous, no blow-off");
    check(particles_after_one_second(true, false) == 0, "nitrous in the race does not blow off");
}

NFSU_TEST_DATA(effects_world_emitters) {
    const auto global = load_defs(game_dir);
    ParticleSystem sys;
    WorldEmitters world(track_1001(game_dir), global, sys);
    check(world.emitters().size() == 65, "Strecke 1001: 65 Emitter, sind " + std::to_string(world.emitters().size()));

    // Every emitter has a texture the renderer loads (the TPK of INGAMEB).
    std::vector<uint32_t> textures;
    for (const TextureImage& t : load_texture_packs(ChunkFile::load(path_join(game_dir, "Global/INGAMEB.BUN"))))
        textures.push_back(t.hash);
    for (const Emitter& e : world.emitters())
        check(std::find(textures.begin(), textures.end(), e.def->texture_hash) != textures.end(),
              "Textur " + e.def->texture_name + " für " + e.def->name);

    // Rhythm of the tug boat: 2 s on, 0.5 s off, without variance.
    const Emitter* boat = find_emitter(world, "XE_Tugboat_01");
    check(boat && boat->state == 1 && near_eq(boat->timer, 2.0f), "Schlepper: an, 2 s");
    for (int i = 0; i < 130; ++i) world.update(1.0f / 60);
    check(boat->state == 0, "Schlepper nach 2,17 s aus");
    for (int i = 0; i < 30; ++i) world.update(1.0f / 60);
    check(boat->state == 1, "Schlepper nach 2,67 s wieder an");

    // A chimney smokes with 6 particles a second when the camera is near, and not from 600 m on.
    ParticleSystem near_sys, far_sys;
    WorldEmitters near_world(track_1001(game_dir), global, near_sys), far_world(track_1001(game_dir), global, far_sys);
    const Emitter* chimney = find_emitter(near_world, "XE_ChimStackA_13");
    check(chimney != nullptr, "Schornstein XE_ChimStackA_13");
    near_sys.set_viewers({emitter_position(*chimney)});
    far_sys.set_viewers({emitter_position(*chimney) + Vec3{100000, 0, 0}});
    for (int i = 0; i < 60; ++i) {
        near_world.update(1.0f / 60);
        far_world.update(1.0f / 60);
    }
    check(near_sys.particle_count() >= 6, "Nah: Rauch, " + std::to_string(near_sys.particle_count()));
    check(far_sys.particle_count() == 0, "Fern: nichts");
}

NFSU_TEST_DATA(effects_landing) {
    const auto defs = load_defs(game_dir);
    // Row 4 of ROAD: XEBO_ROAD from a sum of 1 on, full at 2.
    auto land = [&](float sum, int surf) {
        ParticleSystem sys;
        sys.set_viewers({{0, 0, 0}});
        CarEffects fx(defs, sys);
        CarFxInput car = standing_car();
        car.bottom_out = sum;
        car.ground_surface = surf;
        fx.update(car, 1.0f / 60);
        return sys.build({0, 1, 0}, {0, 0, 1});
    };
    check(land(0.9f, surface::Road).empty(), "unter der Schwelle nichts");
    check(land(1.5f, surface::SolidWall).empty(), "Belag ohne Gruppe: nichts");

    bool smoke = false, sparks_at_rear_axle = false;
    for (const ParticleBatch& b : land(1.5f, surface::Road)) {
        const Vec3 first{b.vertices[0].x, b.vertices[0].y, b.vertices[0].z};
        if (b.def->group != "XEBO_ROAD") continue;
        if (b.def->name == "XEBO_ROAD_SmokeA") smoke = std::fabs(first.x) < 1.0f;  // list 0: the origin
        // List 2 (rear axle, x = -1.2) plus the offset 0.749 of the definition.
        if (b.def->name == "XEBO_ROAD_SprksA") sparks_at_rear_axle = std::fabs(first.x - (-0.45f)) < 0.4f;
    }
    check(smoke, "Staub in der Automitte");
    check(sparks_at_rear_axle, "Funken an der Hinterachse");
}

NFSU_TEST_DATA(effects_landing_from_a_drop) {
    // The physics sums the bump stop impulses (0x476240): resting adds nothing, a fall of 3 m does.
    const std::vector<CarInfo> cars = load_car_infos(ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN")));
    const CarInfo& info = find_car_info(cars, "GOLF");
    const FlatGround ground(0);
    Vehicle v(info, ground);
    v.reset({0, 0, 0}, 0);
    const VehicleControls idle;
    for (int i = 0; i < 120; ++i) v.step(idle, 1.0f / 60);
    const float resting = v.bottom_out_total();
    v.set_pose({0, 0, 3.0f + info.cg_offset.z + info.wheels[0].radius}, {1, 0, 0}, {0, 1, 0});
    for (int i = 0; i < 120; ++i) v.step(idle, 1.0f / 60);
    check(resting == 0, "in Ruhe kein Aufsetzen");
    check(v.bottom_out_total() > 1.0f, "Fall: Summe über der Schwelle, ist " + std::to_string(v.bottom_out_total()));
}

NFSU_TEST(effects_lamp_flares) {
    // Abbild 0x6f3ef8: Stern innen a 0..64, Farbe (100,120,170,80), Exponent 1.45, Zug 0.8, k 0.01..0.015.
    check(kFlareLayers[0].alpha1 == 64 && kFlareLayers[0].color1[2] == 170 && kFlareLayers[2].color1[0] == 128,
          "Lagen 0x6f3ef8..");
    check(kFlareTextureHashes[2] == string_hash("HEADLIGHTGLOW") &&
              kFlareTextureHashes[0] == string_hash("HEADLIGHTFLAREINNER") &&
              kFlareTextureHashes[1] == string_hash("HEADLIGHTFLAREOUTER"),
          "Texturen 0x6f3ee8 = HEADLIGHTFLAREINNER/OUTER/GLOW");
    check(flare_distance_fade(1000, 0) == 1 && near_eq(flare_distance_fade(36000, 0), 0.5f) &&
              flare_distance_fade(40001, 0) < 0,
          "Ausblenden 32000..40000 (Abstand²)");

    // Scheinwerfer zeigt aufs Auge, 10 m entfernt, Brennweite 512 Pixel: k = 10/512 = 0.0195 -> 0.015 (kmax).
    // Lage 0: x = 1, a = 64, halbe Kante = 64 * 0.015 * 1.5 = 1.44 m; Farbe (100,120,170,80).
    FlareLight l;
    l.position = {10, 0, 0};
    l.direction = {-1, 0, 0};
    l.type = 0;
    FlareView v;
    v.eye = {0, 0, 0};
    v.forward = {1, 0, 0};
    v.right = {0, -1, 0};
    v.up = {0, 0, 1};
    v.focal_pixels = 512;
    std::vector<FlareQuad> q;
    build_flare(l, v, q);
    check(q.size() == 2, "Typ 0: zwei Lagen");
    if (q.size() == 2) {
        const float half = (q[0].corners[1].z - q[0].corners[2].z) * 0.5f;
        check(near_eq(half, 1.44f, 1e-3f), "halbe Kante 1.44 m, ist " + std::to_string(half));
        check(q[0].corners[0].color == 0x506478aau, "Farbe ARGB 80,100,120,170");
        check(near_eq(q[0].corners[0].x, 10 - 0.8f, 1e-4f), "Mitte 0.8 m zum Auge gezogen");
    }
    // Von hinten: einseitig, f = 0 -> Lage 0 a = 0 (nichts), Lage 1 a = 28 bleibt (a0 = a1).
    l.direction = {1, 0, 0};
    q.clear();
    build_flare(l, v, q);
    check(q.size() == 1 && q[0].texture == 1, "von hinten nur der Ring (a0 = a1 = 28)");
    check(car_light_intensity(0, 0, false) == 1.0f && near_eq(car_light_intensity(1, 0, false), 0.7f) &&
              car_light_intensity(1, 1, false) == 1.0f,
          "Stärken 0x56d8d0: Scheinwerfer 1, Rücklicht 0.7, gebremst 1");
    const bool traffic = true;
    const bool lights_off = false;
    check(car_light_intensity(0, 0, traffic) == 1.0f && car_light_intensity(0, 0, traffic, lights_off) == 0.0f &&
              near_eq(car_light_intensity(1, 0, traffic), 0.85f) && car_light_intensity(1, 1, traffic) == 1.0f,
          "Verkehr: Scheinwerfer mit LightsOnForDraw 1 (sonst 0), Rücklicht 0.85");
}

// 0x545180 and 0x56d96d: 3 * F / (distance - 3 m) pixels, none below 4.
NFSU_TEST(effects_small_cars_without_lights) {
    FlareView v;
    v.forward = {1, 0, 0};
    v.focal_pixels = 100;
    check(car_size_in_pixels(v, {63, 0, 0}) == 5 && car_size_in_pixels(v, {4, 0, 0}) == 200, "size, limit when close");
    check(car_size_in_pixels(v, {-3.5f, 0, 0}) == 0 && car_size_in_pixels(v, {-2.5f, 0, 0}) == 200,
          "nothing from 3 m behind the camera on");
    const bool split = true, whole = false;
    check(car_lights_in_reach(v, {77, 0, 0}, whole) && !car_lights_in_reach(v, {79, 0, 0}, whole),
          "4 pixels at 78 m with a focal length of 100");
    check(car_lights_in_reach(v, {50, 0, 0}, split) && !car_lights_in_reach(v, {63, 0, 0}, split),
          "split screen: 0.7 of the size");
}

// 0x404286..0x4042ac: the exhaust flames of the car the camera is in, and all of them in the mirror.
NFSU_TEST_DATA(effects_flames_from_inside) {
    const auto defs = load_particle_defs(ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN")));
    ParticleSystem system;
    system.set_viewers({Vec3{}});
    CarEffects effects(defs, system);
    for (const int id : {1, 2}) {
        CarFxInput car;
        car.id = id;
        car.nitro = true;
        car.exhausts = {Mat4::identity()};
        for (int i = 0; i < 30; ++i) effects.update(car, 1.0f / 60);
    }
    const auto flames = [&](const FlameView& view) {
        size_t vertices = 0;
        for (const ParticleBatch& b : system.build({1, 0, 0}, {0, 0, 1}, view)) vertices += b.vertices.size();
        return vertices;
    };
    const size_t all = flames({}), first = flames({2, false}), second = flames({1, false});
    check(all > 0 && first > 0 && second > 0 && first + second == all, "from inside only the own flames are gone");
    check(flames({0, true}) == 0, "no flames in the rear view mirror");
    ParticleEmitterDef smoke;
    smoke.position_kind = 7;  // a rear wheel
    check(!FlameView{1, true}.hides(smoke, 1), "tyre smoke stays");
}

// Own option: only the marker of the broken lamp is dark, the third brake light never breaks.
NFSU_TEST(effects_broken_lamps) {
    BrokenLamps lamps;
    lamps.head_left = lamps.tail_right = true;
    check(lamps.has(string_hash("LEFT_HEADLIGHT")) && !lamps.has(string_hash("RIGHT_HEADLIGHT")), "head lights");
    check(lamps.has(string_hash("RIGHT_BRAKELIGHT")) && !lamps.has(string_hash("LEFT_BRAKELIGHT")), "tail lights");
    check(!lamps.has(0xa2a2fc7cu), "third brake light");
}

NFSU_TEST(effects_reflected_car_lights) {
    // Brake light 2 m behind and 0.5 m above the middle of a car that stands 0.4 m above the road at z = 10.
    CarLightMarker marker;
    marker.type = 1;
    marker.position = {-2, 0.6f, 0.5f};
    marker.direction = normalize(Vec3{-1, 0, 0.5f});
    Mat4 car = Mat4::identity();
    car.m[3][0] = 30;
    car.m[3][2] = 10.4f;
    const FlareLight plain = place_car_light(marker, car, 1);
    const FlareLight own = mirror_car_light(marker, car, 1, std::nullopt);
    check(near_eq(plain.position.z, 10.9f, 1e-4f) && near_eq(own.position.z, 9.9f, 1e-4f),
          "on its wheels: mirrored at the plane of the car (0x56dbcb)");
    check(own.position.x == plain.position.x && own.position.y == plain.position.y, "only the height is mirrored");
    check(near_eq(own.direction.z, -plain.direction.z) && near_eq(own.direction.x, plain.direction.x),
          "the axis is mirrored too (0x5449d0)");
    car.m[3][2] = 13;  // in a jump
    check(near_eq(mirror_car_light(marker, car, 1, 10.0f).position.z, 6.5f, 1e-4f),
          "in the air: mirrored at the ground below, 10 - (13.5 - 10) (0x5448b4)");

    // 8 m behind the light, screen 1024 px wide: k = 8 / 512 = 0.0156 between 0.01 and 0.02 of the layer 0x6f3f70.
    FlareView v;
    v.eye = {20, 0.6f, 9.9f};
    v.forward = {1, 0, 0};
    v.right = {0, -1, 0};
    v.up = {0, 0, 1};
    v.focal_pixels = 512;
    v.mode = 2;
    FlareLight light = own;
    light.direction = {-1, 0, 0};
    std::vector<FlareQuad> q;
    build_flare(light, v, q);
    check(q.size() == 1, "one layer of the brake light");
    if (q.size() == 1) {
        const float half = 30 * (8.0f / 512);
        const float width = q[0].corners[0].y - q[0].corners[1].y, height = q[0].corners[1].z - q[0].corners[2].z;
        check(near_eq(width, 2 * half, 1e-3f), "road reflection: without the factor 1.5 (0x54449c)");
        check(near_eq(height, 20 * half, 1e-3f), "road reflection: ten times as high (0x5445a9)");
    }
}

NFSU_TEST(effects_cube_map_lamps) {
    // Mode 1: fades from 3900 to 4000 m2 (0x6b6360/64) and takes no notice of the axis: layer 0x6f40d8 at x = 0.
    check(flare_distance_fade(3900, 1) == 1 && near_eq(flare_distance_fade(3950, 1), 0.5f) &&
              flare_distance_fade(4001, 1) < 0,
          "cube map: no lamps beyond 63 m");
    FlareLight lamp;
    lamp.position = {0, 0, 10};
    lamp.direction = {0, 0, -1};
    lamp.type = 9;
    FlareView v;
    v.forward = {0, 0, 1};
    v.right = {1, 0, 0};
    v.up = {0, 1, 0};
    v.focal_pixels = 512;
    v.mode = 1;
    std::vector<FlareQuad> q;
    build_flare(lamp, v, q);
    check(q.size() == 1, "cube map: one layer of the street lamp");
    if (q.size() == 1) {
        const float width = q[0].corners[1].x - q[0].corners[0].x;
        check(near_eq(width, 2 * 30 * (10.0f / 512) * 1.5f, 1e-3f), "cube map: size of x = 0, with the factor 1.5");
        check((q[0].corners[0].color >> 24) == 110, "cube map: alpha of x = 0");
    }
}

NFSU_TEST_DATA(effects_street_lamps) {
    // TRACKB1001.lzc: Chunk 0x135102 mit 425 Laternen, alle Typ 9 (Lage 0x6f40d8), Achse nach unten.
    const ChunkFile f = ChunkFile::load(path_join(path_join(game_dir, "Tracks"), "TRACKB1001.lzc"));
    const std::vector<FlareLight> lamps = load_lamp_flares(f);
    check(lamps.size() == 425, "1001: 425 Laternen, ist " + std::to_string(lamps.size()));
    bool all9 = !lamps.empty();
    for (const FlareLight& l : lamps) all9 = all9 && l.type == 9 && l.direction.z < -0.99f;
    check(all9, "alle Typ 9, Achse nach unten (z < -0.99; drei leicht geneigt)");
    if (!lamps.empty())
        check(near_eq(lamps[0].position.x, 1519.589f, 1e-2f) && near_eq(lamps[0].position.z, 71.685f, 1e-2f),
              "erste Laterne bei (1519.6, -248.8, 71.7)");
    // Unter der Laterne, 10 m tiefer: f = 1, a = 100, k = 10 / 512 = 0.0195 (in 0.001..0.1), halbe Kante
    // 100 * 0.0195 * 1.5 = 2.93 m, Farbe (110, 100, 75), Alpha 150.
    FlareView v;
    v.eye = {0, 0, 0};
    v.forward = {0, 0, 1};
    v.right = {1, 0, 0};
    v.up = {0, 1, 0};
    v.focal_pixels = 512;
    FlareLight l;
    l.position = {0, 0, 10};
    l.direction = {0, 0, -1};
    l.type = 9;
    std::vector<FlareQuad> q;
    build_flare(l, v, q);
    check(q.size() == 1 && q[0].texture == 2, "Typ 9: eine Lage mit HEADLIGHTGLOW");
    if (!q.empty()) {
        const float half = (q[0].corners[1].x - q[0].corners[0].x) * 0.5f;
        check(near_eq(half, 100 * (10.0f / 512) * 1.5f, 1e-3f), "Laterne: halbe Kante 2.93 m");
        check(q[0].corners[0].color == 0x966e644bu, "Laterne: ARGB 150,110,100,75");
    }
}
