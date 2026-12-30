#include "fx/car_effects.h"

#include <cmath>
#include <cstring>

#include "core/hash.h"

namespace nfsu::fx {
namespace {

constexpr float kMaxEffectDistance = 150.0f;             // 0x6b7b94 (Qualm), auch 0x6b7c54 im Aufrufer
constexpr float kSpewDistance = 40.0f;                   // 0x6b7b90
constexpr float kMetersPerSecondToMph = 2.237f;          // 0x6cc9f0
constexpr float kBackfireMinGear = 2.0f;                 // 0x6ccc00
constexpr float kBackfireArm = 0.5f;                     // 0x6b7bd8
constexpr float kBackfireFire = 0.75f;                   // 0x6b7bd4
constexpr float kBackfirePerGear = 0.2857142984867096f;  // 0x6ccd58 = 2/7

float clamp01(float v) {
    return v < 0 ? 0.0f : (v > 1.0f ? 1.0f : v);
}

// Zeile -> Stärke wie 0x428a5e..0x428ad8: (Wert - min) / (max - min), auf 0..1 begrenzt.
float row_strength(const SurfaceEffects::Row& row, float value) {
    if (row.max == row.min) return value > row.min ? 1.0f : 0.0f;
    return clamp01((value - row.min) / (row.max - row.min));
}

bool is_wheel_kind(CarFx k) {
    return k == CarFx::SkidSmoke || k == CarFx::TireSpew || k == CarFx::BlownTire || k == CarFx::DriveOnFlatTire;
}

// Position lists of a car (car+0x62c, built by CarRenderInfo 0x56a130): 0 origin, 1 front axle, 2 rear axle, 3 left
// side, 4 right side, 5..8 the wheels, kExhaustList. An effect spawns at every point of its list.
Vec3 list_point(const CarFxInput& car, int list) {
    auto middle = [&](int a, int b) { return (car.wheels[size_t(a)].centre + car.wheels[size_t(b)].centre) * 0.5f; };
    switch (list) {
        case 1:
            return middle(0, 1);
        case 2:
            return middle(2, 3);
        case 3:
            return middle(0, 3);
        case 4:
            return middle(1, 2);
        case 5:
        case 6:
        case 7:
        case 8:
            return car.wheels[size_t(list - 5)].centre;
        default:
            return {};
    }
}

Mat4 moved_to(const Mat4& world, Vec3 local) {
    Mat4 m = world;
    for (int k = 0; k < 3; ++k)
        m.m[3][k] += local.x * world.m[0][k] + local.y * world.m[1][k] + local.z * world.m[2][k];
    return m;
}

Mat4 with_translation(Mat4 m, Vec3 p) {
    m.m[3][0] = p.x;
    m.m[3][1] = p.y;
    m.m[3][2] = p.z;
    return m;
}

}  // namespace

// Aus dem Abbild ab 0x6ef2d0 (Name +0, Zeilen ab +0x40 je 0xc Byte: Gruppenname, min, max).
const std::array<SurfaceEffects, kSurfaceCount> kSurfaceEffects = {{
    {"NONE", {{"", 50, 100}, {"", 50, 100}, {"", 50, 100}, {"", 50, 100}, {"", 50, 100}, {"", 50, 100}, {"", 20, 50}}},
    {"ROAD",
     {{"XETT_ROAD_DR", 20, 100},
      {"", 50, 100},
      {"XETT_ROAD_SK", 5, 40},
      {"XETT_ROAD_SP", 2, 200},
      {"XEBO_ROAD", 1, 2},
      {"", 50, 100},
      {"", 50, 50}}},
    {"ROAD_WET",
     {{"XETT_ROAD_DR", 20, 100},
      {"", 50, 100},
      {"XETT_ROAD_SK", 5, 40},
      {"XETT_ROAD_SP", 2, 200},
      {"XEBO_ROAD", 1, 2},
      {"", 50, 100},
      {"", 50, 50}}},
    {"ROAD_DRIFT",
     {{"XETT_ROAD_DR", 20, 100},
      {"", 50, 100},
      {"XETT_ROAD_SK", 5, 40},
      {"XETT_ROAD_SP", 2, 200},
      {"XEBO_ROAD", 1, 2},
      {"", 50, 100},
      {"", 50, 50}}},
    {"ROAD_SMOKE_1",
     {{"", 20, 100},
      {"", 50, 100},
      {"XEM_ROADSKBLUE", 5, 40},
      {"", 2, 200},
      {"XEBO_ROAD", 1, 2},
      {"", 50, 100},
      {"", 50, 50}}},
    {"ROAD_SMOKE_2",
     {{"", 20, 100},
      {"", 50, 100},
      {"XEM_ROADSKYELW", 5, 40},
      {"", 2, 200},
      {"XEBO_ROAD", 1, 2},
      {"", 50, 100},
      {"", 50, 50}}},
    {"ROAD_SMOKE_3",
     {{"", 20, 100},
      {"", 50, 100},
      {"XEM_ROADSKRED", 5, 40},
      {"", 2, 200},
      {"XEBO_ROAD", 1, 2},
      {"", 50, 100},
      {"", 50, 50}}},
    {"ROAD_BRIDGE",
     {{"XETT_ROAD_DR", 20, 100},
      {"", 50, 100},
      {"XETT_ROAD_SK", 5, 40},
      {"XETT_ROAD_SP", 2, 200},
      {"XEBO_ROAD", 1, 2},
      {"", 50, 100},
      {"", 50, 50}}},
    {"DIRT",
     {{"", 3, 30},
      {"XETT_DIRTRD_DR", 35, 100},
      {"XETT_DIRTRD_SK", 5, 20},
      {"XETT_DIRTRD_SP", 1.5f, 10},
      {"XEBO_DIRT", 1, 2},
      {"", 50, 100},
      {"", 50, 100}}},
    {"GRAVEL",
     {{"", 3, 30},
      {"XETT_DIRTRD_DR", 35, 100},
      {"XETT_DIRTRD_SK", 5, 20},
      {"XETT_DIRTRD_SP", 1.5f, 10},
      {"XEBO_DIRT", 1, 2},
      {"", 50, 100},
      {"", 50, 100}}},
    {"ROUGH_ROAD",
     {{"XETT_RRCSSW_DR", 15, 100},
      {"", 50, 100},
      {"XETT_RRCSSW_SK", 5, 20},
      {"XETT_RRCSSW_SP", 2, 100},
      {"XEBO_ROAD", 1, 2},
      {"", 50, 100},
      {"", 50, 100}}},
    {"COBBLESTONE",
     {{"XETT_RRCSSW_DR", 15, 100},
      {"", 50, 100},
      {"XETT_RRCSSW_SK", 5, 20},
      {"XETT_RRCSSW_SP", 2, 100},
      {"XEBO_ROAD", 1, 2},
      {"", 50, 100},
      {"", 50, 100}}},
    {"STAIRS",
     {{"XETT_RRCSSW_DR", 15, 100},
      {"", 50, 100},
      {"XETT_RRCSSW_SK", 5, 20},
      {"XETT_RRCSSW_SP", 2, 100},
      {"XEBO_ROAD", 1, 2},
      {"", 50, 100},
      {"", 50, 100}}},
    {"PUDDLE",
     {{"XETT_PUDDLE_DRSL", 3, 30},
      {"XETT_PUDDLE_DR", 35, 100},
      {"XETT_PUDDLE_SK", 5, 20},
      {"XETT_PUDDLE_SP", 1, 100},
      {"", 0.6f, 3},
      {"", 50, 100},
      {"", 50, 100}}},
    {"DEEP_WATER",
     {{"XETT_DEEPWATER_DRSL", 3, 30},
      {"XETT_DEEPWATER_DR", 35, 100},
      {"XETT_DEEPWATER_SK", 5, 20},
      {"XETT_DEEPWATER_SP", 1, 100},
      {"", 0.6f, 3},
      {"", 50, 100},
      {"", 50, 100}}},
    {"GRASS",
     {{"", 3, 30},
      {"XETT_XETT_GRASS_DR", 35, 100},
      {"XETT_GRASS_SK", 5, 20},
      {"XETT_GRASS_SP", 2, 200},
      {"XEBO_DIRT", 1, 2},
      {"XECS_GRASS", 15, 100},
      {"XECS_GRASS", 15, 50}}},
    {"SIDEWALK",
     {{"XETT_RRCSSW_DR", 15, 100},
      {"", 50, 100},
      {"XETT_RRCSSW_SK", 5, 20},
      {"XETT_RRCSSW_SP", 2, 100},
      {"XEBO_ROAD", 1, 2},
      {"", 50, 100},
      {"", 50, 100}}},
    {"WOOD",
     {{"", 20, 100},
      {"", 50, 100},
      {"", 20, 20},
      {"", 20, 100},
      {"", 0.6f, 3},
      {"XECS_WOOD_WALL", 4, 15},
      {"XECS_WOOD_WALL", 15, 50}}},
    {"PLASTIC",
     {{"", 20, 100},
      {"", 50, 100},
      {"", 20, 20},
      {"", 20, 100},
      {"", 0.6f, 3},
      {"XECS_PLASTIC_WALL", 4, 15},
      {"XECS_PLASTIC_WALL", 15, 50}}},
    {"GLASS",
     {{"", 20, 100},
      {"", 50, 100},
      {"", 20, 20},
      {"", 20, 100},
      {"", 0.6f, 3},
      {"XECS_GLASS_WALL", 4, 15},
      {"XECS_GLASS_WALL", 15, 50}}},
    {"SOLID_WALL",
     {{"", 20, 100},
      {"", 50, 100},
      {"", 20, 100},
      {"", 20, 100},
      {"", 0.6f, 3},
      {"XECS_SOLID_WALL", 10, 15},
      {"XECS_SOLID_WALL", 15, 50}}},
    {"SEE_THROUGH_WALL",
     {{"", 20, 100}, {"", 50, 100}, {"", 20, 100}, {"", 20, 100}, {"", 0.6f, 3}, {"", 10, 15}, {"", 15, 50}}},
    {"PLANT", {{"", 15, 100}, {"", 50, 100}, {"", 2, 100}, {"", 5, 100}, {"", 0.6f, 3}, {"", 50, 100}, {"", 50, 100}}},
    {"POST", {{"", 15, 100}, {"", 50, 100}, {"", 2, 100}, {"", 5, 100}, {"", 0.6f, 3}, {"", 50, 100}, {"", 50, 100}}},
    {"PILLAR", {{"", 15, 100}, {"", 50, 100}, {"", 2, 100}, {"", 5, 100}, {"", 0.6f, 3}, {"", 50, 100}, {"", 50, 100}}},
    {"METAL_GRATE",
     {{"", 15, 100}, {"", 50, 100}, {"", 2, 100}, {"", 5, 100}, {"", 0.6f, 3}, {"", 50, 100}, {"", 50, 100}}},
    {"METAL", {{"", 15, 100}, {"", 50, 100}, {"", 2, 100}, {"", 5, 100}, {"", 0.6f, 3}, {"", 50, 100}, {"", 50, 100}}},
    {"CHAINLINK",
     {{"", 15, 100}, {"", 50, 100}, {"", 2, 100}, {"", 5, 100}, {"", 0.6f, 3}, {"", 50, 100}, {"", 50, 100}}},
    {"CAR",
     {{"", 15, 100}, {"", 50, 100}, {"", 2, 100}, {"", 5, 100}, {"", 0.6f, 3}, {"XECI_CAR", 10, 15}, {"", 2, 4}}},
}};

const char* car_fx_name(CarFx kind) {
    static const char* const kNames[] = {"CARFX_NONE",
                                         "CARFX_DRIVE_OVER",
                                         "CARFX_DRIVE_OVER2",
                                         "CARFX_SKID_SMOKE",
                                         "CARFX_TIRE_SPEW",
                                         "CARFX_BOTTOM_OUT",
                                         "CARFX_DAM_RADIATOR",
                                         "CARFX_DAM_ENGINE",
                                         "CARFX_BLOWN_TIRE",
                                         "CARFX_DRIVE_ON_FLAT_TIRE",
                                         "CARFX_NITRO",
                                         "CARFX_EXHAUST_SMOKE",
                                         "CARFX_EXHAUST_BLOWOFF",
                                         "CARFX_NOS_BLOWOFF"};
    const int k = int(kind);
    return k >= 0 && k < int(sizeof(kNames) / sizeof(kNames[0])) ? kNames[k] : "CARFX_NONE";
}

float skid_ramp(float t) {
    // 0x6b7bc4.. = 0.15, 0.7, 2.0, 4.0; Faktoren 0 (0x6cc7a4), 0.25 (0x6cc90c), 0.5 (0x6cc7dc), 0.75 (0x6cca08), 1
    if (t < 0.15f) return 0.0f;
    if (t < 0.7f) return 0.25f;
    if (t < 2.0f) return 0.5f;
    if (t < 4.0f) return 0.75f;
    return 1.0f;
}

struct CarEffects::CarState {
    int id = 0;
    std::array<float, 4> slide_time{};        // car+0x8ac
    std::array<float, 4> skid_level{};        // car+0x3a4
    bool backfire_armed = false;              // car+0x83d
    std::vector<std::vector<Emitter>> lists;  // car+0x4d4 +0x544: je Effektart die Emitter dieses Autos
};

CarEffects::CarEffects(const std::vector<ParticleEmitterDef>& defs, ParticleSystem& system)
    : defs_(defs), system_(system) {
    // Tabelle 0x734460: Zeile * 29 + Oberfläche. Emitter je Definition, deren Gruppe der Name dieser Zelle ist.
    surface_lists_.resize(7 * kSurfaceCount);
    for (int row = 0; row < 7; ++row)
        for (int s = 0; s < kSurfaceCount; ++s) {
            const char* group = kSurfaceEffects[size_t(s)].rows[row].group;
            if (!group[0]) continue;
            std::vector<Emitter>& list = surface_lists_[size_t(row * kSurfaceCount + s)];
            for (const ParticleEmitterDef& d : defs_)
                if (d.group == group) {
                    Emitter e;
                    e.def = &d;
                    list.push_back(e);
                }
        }
    for (const ParticleEmitterDef& d : defs_)
        if (d.group.rfind("CARFX_BREAK_", 0) == 0) glass_.emplace_back().def = &d;
}

CarEffects::~CarEffects() = default;

std::vector<Emitter>& CarEffects::surface_list(int row, int s) {
    if (s < 0 || s >= kSurfaceCount) s = surface::Road;
    return surface_lists_[size_t(row * kSurfaceCount + s)];
}

CarEffects::CarState& CarEffects::state_for(int id) {
    for (auto& c : cars_)
        if (c->id == id) return *c;
    auto c = std::make_unique<CarState>();
    c->id = id;
    c->lists.resize(32);
    for (int k = int(CarFx::DamageRadiator); k <= int(CarFx::NosBlowoff); ++k) {
        const std::string name = car_fx_name(CarFx(k));
        for (const ParticleEmitterDef& d : defs_)
            if (d.group == name) {
                Emitter e;
                e.def = &d;
                c->lists[size_t(k)].push_back(e);
            }
    }
    cars_.push_back(std::move(c));
    return *cars_.back();
}

float CarEffects::skid_level(int car_id, int wheel) const {
    for (const auto& c : cars_)
        if (c->id == car_id && wheel >= 0 && wheel < 4) return c->skid_level[size_t(wheel)];
    return 0;
}

void CarEffects::emit(CarFx kind, const CarFxInput& car, float intensity, int surf, int wheel,
                      const Vec3* velocity_override) {
    if (intensity == 0.0f) return;  // 0x569a1a: param_3 != 0
    const int k = int(kind);
    std::vector<Emitter>* list;
    if (k >= 1 && k <= 5)
        list = &surface_list(k - 1, surf);  // [0x734460] - 0xe8 + (Art * 0x1d + Oberfläche) * 8
    else
        list = &state_for(car.id).lists[size_t(k)];
    const Vec3 velocity = velocity_override ? *velocity_override : car.velocity;  // param_5 sonst car+0x70
    const bool at_wheel = is_wheel_kind(kind) && wheel >= 0 && wheel < 4;
    system_.set_owner_velocity(car.id, car.velocity);
    for (Emitter& e : *list) {
        e.velocity = velocity;
        const int place = at_wheel ? 5 + wheel : e.def->position_kind;
        if (place == kExhaustList) {
            for (const Mat4& marker : car.exhausts) {
                e.transform = marker * car.world;
                system_.emit(e, -intensity, car.id);
            }
        } else {
            e.transform = moved_to(car.world, list_point(car, place));
            system_.emit(e, -intensity, car.id);
        }
    }
}

void CarEffects::surface_drive_over(const CarFxInput& car) {
    const float mph = car.speed * kMetersPerSecondToMph;  // local_44 = car+0x3d4 * 2.237
    const int s = (car.ground_surface >= 0 && car.ground_surface < kSurfaceCount) ? car.ground_surface : surface::Road;
    const SurfaceEffects& se = kSurfaceEffects[size_t(s)];
    float a = se.rows[0].group[0] ? row_strength(se.rows[0], mph) : 0.0f;
    float b = se.rows[1].group[0] ? row_strength(se.rows[1], mph) : 0.0f;
    if (a + b > 0) {
        const float over = (a + b) - 1.0f;
        if (over > 0) {
            // Überlappung: die Zeile mit der kleineren Schwelle gibt 2 * Überschuss ab (0x428b4f..0x428b8d).
            if (se.rows[1].min <= se.rows[0].min) {
                b -= over + over;
                if (b <= 0) b = 0;
            } else {
                a -= over + over;
            }
        }
        if (a > 0) emit(CarFx::DriveOver, car, a, s, -1, nullptr);
        if (b > 0) emit(CarFx::DriveOver2, car, b, s, -1, nullptr);
    }
    landing(car, s);
}

// 0x428bde..0x428c84: the bump stop impulses of all four wheels, row 4 of the surface under the car.
void CarEffects::landing(const CarFxInput& car, int s) {
    const SurfaceEffects::Row& row = kSurfaceEffects[size_t(s)].rows[4];
    if (car.bottom_out > row.min) emit(CarFx::BottomOut, car, row_strength(row, car.bottom_out), s, -1, nullptr);
}

void CarEffects::update(const CarFxInput& car, float dt) {
    CarState& st = state_for(car.id);
    int grounded = 0;

    for (int i = 0; i < 4; ++i) {
        const CarFxWheel& w = car.wheels[size_t(i)];
        if (!w.grounded) continue;
        ++grounded;
        const int s = (w.surface >= 0 && w.surface < kSurfaceCount) ? w.surface : surface::Road;
        const SurfaceEffects::Row& skid = kSurfaceEffects[size_t(s)].rows[2];
        const float slip = std::sqrt(w.slip_x * w.slip_x + w.slip_y * w.slip_y);
        // Qualm (0x428742..0x4288ce)
        if (car.camera_distance >= kMaxEffectDistance || slip <= skid.min) {
            st.slide_time[size_t(i)] = 0;
        } else {
            st.slide_time[size_t(i)] += dt;
            if (skid.group[0]) {
                const float frac = (slip - skid.min) / (skid.max - skid.min);
                const float level = clamp01(frac * skid_ramp(st.slide_time[size_t(i)]));
                st.skid_level[size_t(i)] = level;
                if (level > 0) emit(CarFx::SkidSmoke, car, level, s, i, nullptr);
            }
        }
        // Spritzer (0x4288e8..0x4289dc): unter 40 m, nicht an den Rädern 0 und 1, Schlupf längs über min.
        const SurfaceEffects::Row& spew = kSurfaceEffects[size_t(s)].rows[3];
        if (car.camera_distance < kSpewDistance && !w.front && w.slip_x > spew.min && spew.group[0]) {
            const float level = clamp01((w.slip_x - spew.min) / (spew.max - spew.min));
            if (level > 0) {
                // Geschwindigkeit = (Schlupf x, y, 0) im Radraum + Autogeschwindigkeit (vermutet: Radraum = Autoraum).
                const Vec3 local{w.slip_x, w.slip_y, 0};
                const Vec3 v{local.x * car.world.m[0][0] + local.y * car.world.m[1][0] + car.velocity.x,
                             local.x * car.world.m[0][1] + local.y * car.world.m[1][1] + car.velocity.y,
                             local.x * car.world.m[0][2] + local.y * car.world.m[1][2] + car.velocity.z};
                emit(CarFx::TireSpew, car, level, s, i, &v);
            }
        }
    }

    if (grounded > 2) surface_drive_over(car);

    // Nitro (0x428e3c..0x428e5e): solange aktiv, Stärke 1.
    if (car.nitro) emit(CarFx::Nitro, car, 1.0f, surface::Road, -1, nullptr);

    // Fehlzündung (0x428e63..0x428f35): nur das Spielerauto ab Gang 2. Scharf, sobald die Drehzahl auf die Hälfte
    // des Bereichs (max - Leerlauf) fällt, Zündung, sobald sie wieder 3/4 erreicht; Stärke Gang * 2/7.
    if (car.human && car.gear >= kBackfireMinGear) {
        const float range = car.max_rpm - car.idle_rpm;
        if (!st.backfire_armed) {
            if (car.rpm <= range * kBackfireArm) st.backfire_armed = true;
        } else if (!(car.rpm < range * kBackfireFire)) {
            emit(CarFx::Nitro, car, car.gear * kBackfirePerGear, 1, -1, nullptr);
            st.backfire_armed = false;
        }
    }

    // Purge (0x428f3c..0x428faf): nitrous that burns before the start also blows off beside the bonnet.
    if (car.nitro && car.before_start) emit(CarFx::NosBlowoff, car, 1.0f, surface::Road, -1, nullptr);
}

void CarEffects::break_glass(const std::string& group, const Mat4& frame, Vec3 velocity, float strength) {
    for (Emitter& e : glass_) {
        if (e.def->group != group) continue;
        e.transform = frame;
        e.velocity = velocity;
        system_.emit(e, -strength, 0);
    }
}

// 0x466350 takes the surface of the two with the higher priority (+0x30): a car has 0, a wall 0.1, the surfaces of the
// street props 0 to 0.5. An unknown one is NONE.
int CarEffects::contact_surface(const BodyContact& c) {
    if (c.with_car) return surface::Car;
    if (c.prop_surface == 0) return surface::SolidWall;
    for (size_t i = 0; i < kSurfaceEffects.size(); ++i)
        if (string_hash(kSurfaceEffects[i].name) == c.prop_surface) return static_cast<int>(i);
    return surface::kNone;
}

void CarEffects::contact(const BodyContact& c) {
    const int s = contact_surface(c);
    const Mat4 frame = with_translation(Mat4::identity(), c.point);
    auto fire = [&](int row, float value, Vec3 velocity) {
        const SurfaceEffects::Row& r = kSurfaceEffects[size_t(s)].rows[row];
        if (value <= r.min) return;
        const float strength = row_strength(r, value);
        for (Emitter& e : surface_list(row, s)) {
            e.transform = frame;
            e.velocity = velocity;
            system_.emit(e, -strength, 0);  // 0x598260 passes no carrier
        }
    };
    fire(6, c.sliding, c.velocity);  // 0x4658ef..0x465a05
    fire(5, c.impulse, {});          // 0x465a2e..0x465aa7
}

}  // namespace nfsu::fx
