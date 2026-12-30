#include "fx/particle_system.h"

#include <algorithm>
#include <cmath>

#include "core/hash.h"

namespace nfsu::fx {
namespace {

constexpr float kPi = 3.14159265358979f;
constexpr float kDegreesToAngle16 = 182.044449f;   // 0x6ccd0c = 65536 / 360
constexpr float kTicksPerSecond = 1024.0f;         // 0x6cc8e0
constexpr float kSecondsPerTick = 0.0009765625f;   // 0x6cc8e4 = 1 / 1024
constexpr float kSpeedScale = 128.0f;              // 0x6cc7c4
constexpr float kInvSpeedScale = 0.0078125f;       // 0x6cc7cc = 1 / 128
constexpr float kDirectionScale = 127.0f;          // 0x6ccb34
constexpr float kInvDirectionScale = 0.00787402f;  // 0x6ccbec = 1 / 127
constexpr float kMaxLife = 60.0f;                  // 0x6cc8b0
constexpr float kMaxSpeedPacked = 65535.0f;        // 0x6ccd08
constexpr float kMaxInterval = 240.0f;             // 0x6cc91c
constexpr float kIdleInterval = 0.1f;              // 0x6cc7b8
constexpr float kMinInterval = 1.0f / 10000;       // the rates of the game are far below 10000 a second

// Particles_DrawSystem 0x4041f0..0x404227 hasht "XETT_RoadSDr_SprayA" und überspringt seine Partikel beim
// Zeichnen (als Zahl, weil v141 string_hash im constexpr-Kontext als Überlauf warnt; Test prüft den Namen).
constexpr uint32_t kNeverDrawn = 0xccf7bd61u;

int ftol(float v) {
    return static_cast<int>(v);
}  // _ftol 0x674898 schneidet ab

// Grad -> 16-Bit-Winkel wie 0x403150..0x40316e: ftol(Grad * 65536) / 360 (ganzzahlig, Richtung 0).
int angle16_from(float degrees_times_65536) {
    return ftol(degrees_times_65536) / 360;
}

float angle16_radians(int a) {
    return float(uint16_t(a)) * (2.0f * kPi / 65536.0f);
}

Mat4 rotation_x(int a) {  // 0x40b990 (Zeilen wie D3DXMatrixRotationX)
    const float c = std::cos(angle16_radians(a)), s = std::sin(angle16_radians(a));
    Mat4 m = Mat4::identity();
    m.m[1][1] = c;
    m.m[1][2] = s;
    m.m[2][1] = -s;
    m.m[2][2] = c;
    return m;
}

Mat4 rotation_y(int a) {  // 0x40ba40
    const float c = std::cos(angle16_radians(a)), s = std::sin(angle16_radians(a));
    Mat4 m = Mat4::identity();
    m.m[0][0] = c;
    m.m[0][2] = -s;
    m.m[2][0] = s;
    m.m[2][2] = c;
    return m;
}

Mat4 rotation_z(int a) {  // 0x40b930
    const float c = std::cos(angle16_radians(a)), s = std::sin(angle16_radians(a));
    Mat4 m = Mat4::identity();
    m.m[0][0] = c;
    m.m[0][1] = s;
    m.m[1][0] = -s;
    m.m[1][1] = c;
    return m;
}

Vec3 transform_normal(Vec3 v, const Mat4& m) {
    return {v.x * m.m[0][0] + v.y * m.m[1][0] + v.z * m.m[2][0], v.x * m.m[0][1] + v.y * m.m[1][1] + v.z * m.m[2][1],
            v.x * m.m[0][2] + v.y * m.m[1][2] + v.z * m.m[2][2]};
}

Vec3 transform_point(Vec3 v, const Mat4& m) {
    return transform_normal(v, m) + Vec3{m.m[3][0], m.m[3][1], m.m[3][2]};
}

int8_t pack_direction(float v) {
    return static_cast<int8_t>(ftol(v * kDirectionScale));
}

}  // namespace

void ParticleSystem::set_viewers(const std::vector<Vec3>& eyes) {
    viewers_.assign(eyes.begin(), eyes.begin() + (std::min)(eyes.size(), size_t(kMaxViewers)));
}

void ParticleSystem::set_owner_velocity(int owner, Vec3 velocity) {
    for (auto& o : owners_)
        if (o.first == owner) {
            o.second = velocity;
            return;
        }
    owners_.push_back({owner, velocity});
}

Vec3 ParticleSystem::owner_velocity(int owner) const {
    for (const auto& o : owners_)
        if (o.first == owner) return o.second;
    return {};
}

size_t ParticleSystem::group_count() const {
    size_t n = 0;
    for (const Group& g : groups_) n += g.active ? 1 : 0;
    return n;
}

void ParticleSystem::clear() {
    groups_.clear();
    particle_count_ = 0;
}

int ParticleSystem::acquire_group(Emitter& e, int owner) {
    // 0x402e8e..0x402f03: vorhandene Gruppe nur, wenn sie zu diesem Emitter und Träger gehört.
    if (e.group >= 0 && size_t(e.group) < groups_.size()) {
        const Group& g = groups_[size_t(e.group)];
        if (g.active && g.emitter == &e && g.owner == owner) return e.group;
    }
    if (group_count() >= kMaxGroups) {
        // Pool voll: das Spiel nimmt dann den alten Zeiger +0x20 (falls vorhanden) weiter.
        return (e.group >= 0 && size_t(e.group) < groups_.size() && groups_[size_t(e.group)].active) ? e.group : -1;
    }
    size_t index = groups_.size();
    for (size_t i = 0; i < groups_.size(); ++i)
        if (!groups_[i].active) {
            index = i;
            break;
        }
    if (index == groups_.size()) groups_.emplace_back();
    Group& g = groups_[index];
    g.def = e.def;
    g.emitter = &e;
    g.owner = owner;
    g.particles.clear();
    g.active = true;
    e.group = int(index);
    return int(index);
}

// 0x402dae: Startwert des Emitters aus dem globalen Zustand.
void ParticleSystem::seed(Emitter& e) {
    if (e.seed != 0) return;
    global_seed_ = next_random(global_seed_);
    e.seed = global_seed_ & 0x7fffffffu;
}

float ParticleSystem::draw(Emitter& e) {
    seed(e);
    e.seed = next_random(e.seed);
    return random01(e.seed);
}

void ParticleSystem::emit(Emitter& e, float amount, int owner) {
    const ParticleEmitterDef* d = e.def;
    if (!d) return;

    // 0x402d54..0x402dac: Reichweite gegen höchstens drei Betrachter.
    const Vec3 origin{e.transform.m[3][0], e.transform.m[3][1], e.transform.m[3][2]};
    bool near = false;
    for (size_t i = 0; i < viewers_.size() && i < size_t(kMaxViewers) && !near; ++i) {
        const Vec3 v = origin - viewers_[i];
        if (std::sqrt(dot(v, v)) <= d->range) near = true;
    }
    seed(e);
    if (!near) return;
    if (!(e.state == 1 || amount < 0)) return;

    // 0x402e28..0x402e72: Menge = Zeit dieses Bildes (höchstens Restzeit des Takts) oder Stärke.
    float remaining = amount;
    if (amount < 0)
        remaining = -amount;
    else if (e.timer != 0 && amount > e.timer)
        remaining = e.timer;

    float interval = e.accumulator;
    if (remaining > interval) {
        const int gi = acquire_group(e, owner);
        if (gi >= 0) {
            Group& group = groups_[size_t(gi)];
            // Vorberechnungen 0x402f0b..0x403085
            const float frames = d->random_frame ? d->frame_count() : 1.0f;
            const float rotation_span = d->rotation_range * kDegreesToAngle16;
            const float rotation_start = rotation_span * -0.5f;
            const float spread_half = d->spread * 0.5f;
            const float rate_span = d->rate_var * d->rate, rate_min = d->rate - rate_span;
            const float speed_span = d->speed_var * d->speed, speed_min = d->speed - speed_span;
            const float life_span = d->life_var * d->life, life_min = d->life - life_span;
            const float inherit_span = d->inherit_var * d->inherit, inherit_min = d->inherit - inherit_span;
            const Vec3 half_box = d->box * 0.5f;
            const Vec3 up_axis{e.transform.m[2][0], e.transform.m[2][1], e.transform.m[2][2]};
            uint32_t x = e.seed;

            do {
                remaining -= interval;
                // Richtung
                Vec3 dir;
                if (d->direction_mode) {
                    const uint32_t s1 = next_random(x), s2 = next_random(s1);
                    const int yaw = angle16_from((random01(s2) * 360.0f - 180.0f) * 65536.0f);
                    const int pitch = angle16_from((random01(s1) * d->spread - spread_half) * 65536.0f);
                    const Vec3 flat{std::cos(angle16_radians(yaw)), std::sin(angle16_radians(yaw)), 0.0f};
                    dir = transform_normal(transform_normal(flat, rotation_y(pitch)), e.transform);
                    x = s2;
                } else {
                    const uint32_t s1 = next_random(x), s2 = next_random(s1), s3 = next_random(s2);
                    Mat4 m = rotation_x(angle16_from((random01(s1) * d->spread - spread_half) * 65536.0f));
                    m = m * rotation_y(angle16_from((random01(s2) * d->spread - spread_half) * 65536.0f));
                    m = m * rotation_z(angle16_from((random01(s3) * d->spread - spread_half) * 65536.0f));
                    dir = transform_normal(up_axis, m);
                    x = s3;
                }
                // Ort im Quader um offset, dann in die Welt (0x4033fb..0x403509)
                const uint32_t px = next_random(x), py = next_random(px), pz = next_random(py);
                const Vec3 local{random01(px) * d->box.x - half_box.x + d->offset.x,
                                 random01(py) * d->box.y - half_box.y + d->offset.y,
                                 random01(pz) * d->box.z - half_box.z + d->offset.z};
                const Vec3 position = transform_point(local, e.transform);
                const uint32_t pf = next_random(pz);
                const uint8_t frame = static_cast<uint8_t>(ftol(random01(pf) * frames));
                const uint32_t pl = next_random(pf);
                float life = random01(pl) * life_span + life_min;
                const uint32_t pr = next_random(pl);
                const float rotation = random01(pr) * rotation_span + rotation_start;
                const uint32_t ps = next_random(pr);
                float speed = random01(ps) * speed_span + speed_min;
                x = ps;

                // Mitnahme der Emittergeschwindigkeit (0x40364e..0x403767)
                float inherit = 0;
                if (inherit_min != 0.0f) {
                    x = next_random(x);
                    inherit = random01(x) * inherit_span + inherit_min;
                    if (inherit <= 0)
                        inherit = 0;
                    else if (inherit > 1.0f)
                        inherit = 1.0f;
                    if (!d->follow_owner) {
                        const Vec3 v = e.velocity * inherit + dir * speed;
                        speed = std::sqrt(dot(v, v));
                        if (speed > 0) dir = v * (1.0f / speed);
                    }
                }
                uint16_t rot16 = static_cast<uint16_t>(ftol(rotation) & 0xfffe);
                if (d->random_spin) rot16 = static_cast<uint16_t>(rot16 | (x & 1u));
                if (life > kMaxLife) life = kMaxLife;

                // Anlegen (0x4037bc..0x4038e0)
                if (!e.muted) {
                    skip_toggle_ = low_detail_ ? !skip_toggle_ : false;
                    if (particle_count_ < kMaxParticles && !skip_toggle_) {
                        Particle p;
                        p.life = static_cast<int16_t>(ftol(life * kTicksPerSecond));
                        p.rotation = rot16;
                        p.speed = static_cast<uint16_t>(ftol((std::min)(speed * kSpeedScale, kMaxSpeedPacked)));
                        p.inherit = static_cast<uint8_t>(ftol(inherit * 255.0f));
                        p.position = position;
                        p.direction[0] = pack_direction(dir.x);
                        p.direction[1] = pack_direction(dir.y);
                        p.direction[2] = pack_direction(dir.z);
                        p.frame = frame;
                        group.particles.push_back(p);
                        ++particle_count_;
                    }
                }
                // Abstand zum nächsten Partikel (0x4038e2..0x403964)
                x = next_random(x);
                const float rate = random01(x) * rate_span + rate_min;
                if (rate <= 0)
                    interval = kIdleInterval;
                else {
                    interval = 1.0f / rate;
                    if (interval > kMaxInterval)
                        interval = kMaxInterval;
                    else if (interval < kMinInterval)
                        interval = kMinInterval;  // only a broken file: the loop must end
                }
            } while (remaining >= interval);

            e.seed = x;
            if (group.particles.empty()) group.active = false;  // 0x403992..0x4039bf
        }
    }
    // 0x4039c5: Weltemitter behalten den Rest, Autoeffekte beginnen beim nächsten Aufruf bei 0.
    e.accumulator = amount >= 0 ? interval - remaining : 0.0f;
}

void ParticleSystem::update(float dt) {
    const int ticks = ftol(dt * kTicksPerSecond);  // 0x403a8d
    for (Group& g : groups_) {
        if (!g.active) continue;
        const ParticleEmitterDef* d = g.def;
        const int frame_mask = (1 << d->atlas_u_bits) * (1 << d->atlas_v_bits) - 1;
        const int period = d->anim_rate ? ftol(kTicksPerSecond / float(int8_t(d->anim_rate))) : 0;
        const float lift = -d->gravity;
        const float drag = d->drag;
        Vec3 carried;  // 0x403dc7: dt * Trägergeschwindigkeit
        const bool follow = d->follow_owner && g.owner != 0 && d->inherit > 0;
        if (follow) carried = owner_velocity(g.owner) * dt;

        size_t out = 0;
        for (size_t i = 0; i < g.particles.size(); ++i) {
            Particle p = g.particles[i];
            const int life = int(p.life) - ticks;
            if (life <= 0) {
                --particle_count_;
                continue;
            }
            int frame = p.frame;
            if (period != 0) frame = (int(p.life) / period - life / period + frame) & frame_mask;

            const float s = float(p.speed) * kInvSpeedScale;
            const float inherit = float(p.inherit) * (1.0f / 255.0f);
            float vx = float(p.direction[0]) * kInvDirectionScale * s;
            float vy = float(p.direction[1]) * kInvDirectionScale * s;
            float vz = float(p.direction[2]) * kInvDirectionScale * s;
            // Widerstand gegen die Bewegung je Achse, quadratisch (0x403ebf..0x403f62)
            const float sx = vx > 0 ? -1.0f : 1.0f;
            const float sy = vy > 0 ? -1.0f : 1.0f;
            const float sz = vz > 0 ? -1.0f : 1.0f;
            vx = vx * vx * drag * dt * sx + vx;
            vy = vy * vy * drag * dt * sy + vy;
            vz = (sz * vz * vz * drag + lift) * dt + vz;
            p.position.x += vx * dt;
            p.position.y += vy * dt;
            p.position.z += vz * dt;
            if (d->follow_owner) p.position = p.position + carried * inherit;

            const float speed = std::sqrt(vx * vx + vy * vy + vz * vz);
            p.speed = static_cast<uint16_t>(ftol(speed * kSpeedScale));
            if (speed > 0) {
                const float inv = 1.0f / speed;
                p.direction[0] = pack_direction(inv * vx);
                p.direction[1] = pack_direction(inv * vy);
                p.direction[2] = pack_direction(inv * vz);
            }
            p.life = static_cast<int16_t>(life);
            p.frame = static_cast<uint8_t>(frame);
            g.particles[out++] = p;
        }
        g.particles.resize(out);
        if (g.particles.empty()) g.active = false;  // 0x404069..0x404095
    }
}

bool FlameView::hides(const ParticleEmitterDef& def, int owner) const {
    if (owner == 0 || def.position_kind != kExhaustList) return false;
    return mirror || owner == inside_owner;
}

std::vector<ParticleBatch> ParticleSystem::build(Vec3 camera_right, Vec3 camera_up, const FlameView& flames) const {
    std::vector<ParticleBatch> out;
    build_into(camera_right, camera_up, flames, out);
    return out;
}

void ParticleSystem::build_into(Vec3 camera_right, Vec3 camera_up, const FlameView& flames,
                                std::vector<ParticleBatch>& out) const {
    for (ParticleBatch& b : out) b.vertices.clear();
    size_t used = 0;
    for (const Group& g : groups_) {
        if (!g.active || g.particles.empty()) continue;
        const ParticleEmitterDef* d = g.def;
        if (d->key == kNeverDrawn || flames.hides(*d, g.owner)) continue;
        const bool merge = used > 0 && out[used - 1].def && out[used - 1].def->texture_hash == d->texture_hash;
        if (!merge && used == out.size()) out.emplace_back();
        ParticleBatch& batch = out[merge ? used - 1 : used];
        const size_t start_size = batch.vertices.size();
        const float inv_life = 1.0f / d->life;  // 0x4042e1
        const int u_mask = int(~(~0u << d->atlas_u_bits));
        const int v_mask = int(~(~0u << d->atlas_v_bits));
        const float du = 1.0f / float(1u << d->atlas_u_bits);
        const float dv = 1.0f / float(1u << d->atlas_v_bits);
        batch.vertices.reserve(start_size + g.particles.size() * 4);
        for (const Particle& p : g.particles) {
            const float t = 1.0f - float(p.life) * kSecondsPerTick * inv_life;  // 0x404410..0x404443
            std::array<float, 4> c = evaluate_curve(d->color_curve, t);
            const float size = evaluate_curve(d->size_curve, t)[0];
            for (float& ch : c) ch = ch < 0 ? 0 : (ch > 255.0f ? 255.0f : ch);  // 0x404574..0x404634
            const int alpha = ftol(c[3] * 0.5f);                                // 0x40463c: Alpha halbiert
            if (alpha == 0) continue;
            const uint32_t color = (uint32_t(alpha) << 24) | (uint32_t(ftol(c[0])) << 16) |
                                   (uint32_t(ftol(c[1])) << 8) | uint32_t(ftol(c[2]));
            const float half = size * 0.5f;
            const Vec3 r = camera_right * half, u = camera_up * half;
            const float u0 = float(p.frame & u_mask) * du;
            const float v0 = float((p.frame >> d->atlas_u_bits) & v_mask) * dv;  // 0x404683..0x4046bf
            const Vec3 corners[4] = {p.position + r + u, p.position - r + u, p.position - r - u, p.position + r - u};
            const float uv[4][2] = {{u0, v0}, {u0 + du, v0}, {u0 + du, v0 + dv}, {u0, v0 + dv}};
            for (int k = 0; k < 4; ++k)
                batch.vertices.push_back({corners[k].x, corners[k].y, corners[k].z, color, uv[k][0], uv[k][1]});
        }
        if (!merge && batch.vertices.size() > start_size) {
            batch.def = d;
            ++used;
        }
    }
    out.resize(used);
}

}  // namespace nfsu::fx
