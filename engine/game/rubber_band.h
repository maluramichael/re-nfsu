#pragma once
// Gummiband der KI (RacerAI::UpdateRubberBand 0x44bd10, RacerAI::GetCatchUpTerms 0x44c010) mit der Tabelle
// RacerAITuning (Chunk 0x34b00 in GLOBALB, 523 floats, Lader 0x462070 kopiert sie nach 0x779c78).
// Quelle: Caliko06 docs/re/rivals.md Abschnitte 1.4, 2 und 3, am Dekompilat nachgelesen; Konstanten aus dem
// Speicherabbild (0x6b7754 = -0.005, 0x6b7758 = 0.01, 0x6b775c = 0.05, 0x6ccb88 = 1/9, 0x70077c = {0, 4}).
//
// Alle 0.3 s (Tabelle [521]) je KI-Auto: Skala = S * out2 + 1 + out1, im Fahrzeug höchstens nach oben wirksam
// (car+0x404 = max(Skala, 1), 0x44bff5). Während der ersten Sekunden des Rennens (Satz +0x4c je Können) neutral.
//   out1 = Kurve_k(d) zwischen Können 0 und 9 linear + clamp((v_KI - v_Spieler) * -0.005 / (0.01 d² + 1), ±0.05)
//   out2 = Platzgewinn[i] zwischen Können 0 und 9 linear, i = (Platz Spieler - Platz KI) + 7 (negativ: + 8)
//   d = (Fortschritt KI - Fortschritt Spieler) * Routenlänge in m (+ = KI vorn), Kurve k = 2 * (Runden >= 4) +
//   (Verkehrsstufe 2 oder 3); auf offenen Strecken ([0x78a318]) zählt der Rundenteil nicht.
// Nicht nachgebaut (neutral angenommen): der Faktor max((f - 1) v + 1, Boden) mit f = [[Ziel+0xa8]+0xc] (Bedeutung
// offen, bei f = 1 ohne Wirkung), das Falten von d auf Rundkursen bei [0x78a368], die Aktionsflagge der KI
// ([[ctx+0x3f8]+0x1f2], hier immer gesetzt).
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace nfsu {

class ChunkFile;

struct RacerAiTuning {
    std::array<float, 523> v{};

    float period() const { return v[521]; }  // 0x77a49c: Sekunden zwischen zwei Aktualisierungen
    // Satz je Können (0x779ff8 + 0x54 * Können), Feld +0x34: Wartezeit zwischen zwei Nitroschüssen der KI in s
    // (0x462b30 laut Caliko06 race_ai.md). Daten: 35 bei Können 0, 30 bei Können 9; race_ai.md nennt 35 bis 17 und
    // vermischt damit +0x34 mit +0x38 (rivals.md: 35/30 und 17/15). Bedeutung als Nitro-Wartezeit vermutet.
    float nitro_wait(int skill) const { return v[record(skill) + 13]; }
    // Share of the speed of the road an opponent drives, field +0x14 (0x77a00c, read in 0x44c550).
    float speed_factor(int skill) const { return v[record(skill) + 5]; }
    // So many nodes ahead or behind its own an opponent may read the speed, byte +0x50 (0x77a048).
    int node_reach(int skill) const {
        uint32_t bits = 0;
        std::memcpy(&bits, &v[record(skill) + 20], sizeof(bits));
        return int(bits & 0xffu);
    }
    // Chance to take a branch of the kind Shortcut, field +4 (0x779fec, read in 0x462840). Field +0 is the one for the
    // kind Detour, 0 for every skill.
    float shortcut_chance(int skill) const { return v[record(skill) + 1]; }
    // Chance to notice a car that it could avoid or pass, field +0xc (0x77a004, read in 0x462740).
    float attention(int skill) const { return v[record(skill) + 3]; }
    float node_interval() const { return v[520]; }  // 0x77a498: seconds until it picks another node
    // Skill 0..9 of an opponent without one of its own (0x4b4590): roll 0..1 against the distribution of the
    // difficulty 0..2 (0x77a400 + 0x28 * difficulty).
    int rolled_skill(int difficulty, float roll) const {
        const size_t first = 482 + 10 * size_t(difficulty < 0 ? 0 : difficulty > 2 ? 2 : difficulty);
        for (size_t i = 0; i < 10; ++i)
            if (roll <= v[first + i]) return int(i);
        return 9;
    }

private:
    static size_t record(int skill) { return 224 + size_t(skill < 0 ? 0 : skill > 9 ? 9 : skill) * 21; }
};

// Next roll 0..1 of a race, s is the state.
inline float next_random(uint32_t& s) {
    s = s * 1664525u + 1013904223u;
    return float(s >> 8) * (1.0f / 16777216.0f);
}

// Wirft, wenn GLOBALB den Chunk 0x34b00 nicht in der erwarteten Größe hat.
RacerAiTuning load_racer_ai_tuning(const ChunkFile& globalb);

struct RubberBandInput {
    int skill = 4;           // 0..9 (vtable+0x58 des KI-Fahrers)
    float race_seconds = 0;  // Rennuhr [0x73619c]+0x14 in Sekunden
    float gap_m = 0;         // d: Fortschritt KI minus Spieler mal Routenlänge
    float speed_ai = 0;      // car+0x3d4 (Drag: +0x3d0)
    float speed_player = 0;  // car+0x3d4
    int place_ai = 1;        // +0xa
    int place_player = 1;
    int laps = 2;             // [0x78a31c]
    bool open_route = false;  // [0x78a318]
    // Verkehrsstufe 0..3 (EventDesc +0x134, 0x44c0e0). [0x78a300] in der Zählung von Caliko06, hier [0x78a2f0].
    int traffic_level = 0;
    float strength = 1.0f;  // S = [0x78a404], Schnellrennen 1.0
};

// Rohwert der Skala (ctx+0x4b8). Das Fahrzeug bekommt max(Wert, 1).
float rubber_band_scale(const RacerAiTuning& t, const RubberBandInput& in);

}  // namespace nfsu
