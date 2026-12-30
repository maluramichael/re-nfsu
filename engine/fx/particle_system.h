#pragma once
// Partikelsystem wie "Acid" in Speed.exe, ohne D3D:
//   Ausstoß   ParticleEmitter_Update 0x402d30 (Emitter -> Partikel einer aktiven Gruppe)
//   Bewegung  Particles_UpdateSystem 0x403a60 (Lebenszeit, Atlasbild, Schwerkraft, quadratischer Widerstand)
//   Zeichnen  Particles_DrawSystem 0x404110 (Farb- und Größenkurve, Billboards an Kamera rechts/oben)
// Speicher wie im Spiel (FUN_00402720): Partikel-Pool 1000 ("AcidParticleSlotPool", 0x20 Byte),
// Gruppen-Pool 400 ("AcidActiveGroupSlotPool"), Emitter 600 ("AcidEmitterSlotPool", 0xc0 Byte).
// Der Partikel ist wie im Spiel gepackt (Leben in 1/1024 s, Tempo * 128, Richtung * 127 als Bytes), damit
// Rundung und Verhalten gleich sind.
//
// Zufall: Xorshift x ^= x << 17; x ^= x >> 13; x ^= x << 5 (je Emitter +0x24, Startwert aus dem globalen
// Zustand [0x704304]), Zahl = (x & 0x7fffffff) * 2^-31 (0x6cca54). Den Startwert des globalen Zustands liefert
// das Abbild nur zur Laufzeit (0x54cc6b50), der Wert in der Exe ist nicht gelesen (vermutet egal).
// Winkel laufen wie im Spiel über 16-Bit-Einheiten (65536 = 360°); bSin 0x564b10 ist im Spiel ein Polynom,
// hier std::sin (Abweichung unter 1e-4, vermutet unsichtbar).
#include <array>
#include <cstdint>
#include <vector>

#include "core/math.h"
#include "fx/particle_defs.h"

namespace nfsu::fx {

// AcidParticle (0x20 Byte; Felder ab +8 wie in 0x403820..0x4038cb geschrieben).
struct Particle {
    int16_t life = 0;       // +0x08 Restleben in 1/1024 s
    uint16_t rotation = 0;  // +0x0a Startwinkel (16 Bit), Bit 0 = Drehsinn
    uint16_t speed = 0;     // +0x0c Tempo * 128, höchstens 65535
    uint8_t inherit = 0;    // +0x0e Mitnahme * 255 (nur bei follow_owner)
    Vec3 position;          // +0x10
    int8_t direction[3]{};  // +0x1c Richtung * 127
    uint8_t frame = 0;      // +0x1f Atlasbild
};

// Ein Emitter (AcidEmitter 0xc0, Felder aus 0x402d30/0x402bd0).
struct Emitter {
    const ParticleEmitterDef* def = nullptr;  // +0x1c
    Mat4 transform = Mat4::identity();        // +0x30..+0x6c, Position in Zeile 3 (+0x60)
    Vec3 velocity;                            // +0x70 Geschwindigkeit des Trägers (0x569a00 kopiert car+0x70)
    int state = 1;                            // +0x10: 1 stößt aus (Weltemitter wechseln 0/1)
    float timer = 0;                          // +0x14 Restzeit des Ein/Aus-Takts, 0 = unbegrenzt
    float accumulator = 0;                    // +0x18 Zeit (bzw. Stärke) bis zum nächsten Partikel
    uint32_t seed = 0;                        // +0x24
    bool muted = false;                       // +0x28: Gruppe läuft, neue Partikel entfallen
    int group = -1;                           // +0x20 aktive Gruppe (Index), -1 = keine
};

// Billboard-Ecke wie 0x4046d6..0x404830 (Schrittweite 0x18: xyz, Farbe, uv).
struct ParticleVertex {
    float x, y, z;
    uint32_t color;
    float u, v;
};
static_assert(sizeof(ParticleVertex) == 0x18, "Ecke wie im Spiel (0x18 Byte)");

// Vier Ecken je sichtbarem Partikel, nach Textur gebündelt (eine Gruppe = eine Definition = eine Textur).
struct ParticleBatch {
    const ParticleEmitterDef* def = nullptr;
    std::vector<ParticleVertex> vertices;  // 4 je Partikel, Dreiecke (0,1,2), (0,2,3)
};

// Which exhaust flames a view leaves out (0x404286..0x4042ac): in the rear view mirror all, else those of the car the
// camera is in (camera+0x280, hood and bumper view).
struct FlameView {
    int inside_owner = 0;  // owner number of that car, 0 = the camera is outside
    bool mirror = false;
    bool hides(const ParticleEmitterDef& def, int owner) const;
};

class ParticleSystem {
public:
    static constexpr size_t kMaxParticles = 1000;  // 0x402729 edi = 0x3e8
    static constexpr size_t kMaxGroups = 400;      // 0x402764 edi = 0x190
    static constexpr int kMaxViewers = 3;          // 0x402d68: drei Betrachter (0x403a00)

    explicit ParticleSystem(uint32_t global_seed = 0x54cc6b50u) : global_seed_(global_seed) {}

    // Betrachterpositionen für die Reichweitenprüfung (0x403a00 kopiert die Augen der Ansichten 1, 2, 0 nach
    // System +0x10, +0x20, +0x30). Ohne Betrachter stößt kein Emitter aus.
    void set_viewers(const std::vector<Vec3>& eyes);

    // Grafikstufe [0x700eb0] < 2 (Stufen 0 und 1): nur jeder zweite Partikel entsteht (0x4037c7).
    void set_low_detail(bool low) { low_detail_ = low; }

    // ParticleEmitter_Update 0x402d30. amount > 0: Zeit in s (Weltemitter, Zustand 1 nötig);
    // amount < 0: Autoeffekt mit Stärke -amount (0x569a00 übergibt -Stärke), Zustand egal, Restzeit danach 0.
    // owner: Kennung des Trägers (0 = keiner), owner_velocity für follow_owner.
    void emit(Emitter& emitter, float amount, int owner = 0);

    // Next number 0..1 of the emitter's own generator (0x401f30); seeds it on first use.
    float draw(Emitter& emitter);

    // Geschwindigkeit eines Trägers für Partikel mit follow_owner (im Spiel liest 0x403dca owner+0x70 live).
    void set_owner_velocity(int owner, Vec3 velocity);

    // Particles_UpdateSystem 0x403a60 (ohne den Weltemitter-Takt): Partikel altern und bewegen.
    void update(float dt);

    // Particles_DrawSystem 0x404110 ohne D3D: Ecken je Gruppe. right/up: Spalten 0 und 1 der Blickmatrix
    // (Kamera rechts und oben in Weltkoordinaten, 0x40416c..0x4041be).
    std::vector<ParticleBatch> build(Vec3 camera_right, Vec3 camera_up, const FlameView& flames = {}) const;
    // Same as build, reusing the batch and vertex buffers in out across frames and merging adjacent
    // groups that share a texture into one batch.
    void build_into(Vec3 camera_right, Vec3 camera_up, const FlameView& flames, std::vector<ParticleBatch>& out) const;

    size_t particle_count() const { return particle_count_; }
    size_t group_count() const;
    void clear();

    // Zufallsgenerator des Spiels (für Tests).
    static uint32_t next_random(uint32_t x) {
        x ^= x << 17;
        x ^= x >> 13;
        x ^= x << 5;
        return x;
    }
    static float random01(uint32_t x) { return float(x & 0x7fffffffu) * 4.656612873e-10f; }

private:
    struct Group {
        const ParticleEmitterDef* def = nullptr;
        const Emitter* emitter = nullptr;
        int owner = 0;
        std::vector<Particle> particles;
        bool active = false;
    };

    int acquire_group(Emitter& e, int owner);
    void seed(Emitter& e);  // 0x402dae
    Vec3 owner_velocity(int owner) const;

    std::vector<Group> groups_;
    std::vector<std::pair<int, Vec3>> owners_;
    std::vector<Vec3> viewers_;
    size_t particle_count_ = 0;
    uint32_t global_seed_;
    bool low_detail_ = false;
    bool skip_toggle_ = false;  // [0x78eb88]
};

}  // namespace nfsu::fx
