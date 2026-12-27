#pragma once
// Style-Punkte im Rennen: die Posten-Tabelle von Speed.exe (StyleItem 0x436070..0x436ba0), die Auslöser
// (MiscStyleManager 0x43f240..0x43fbb0, Drift-Zusatzposten 0x43ef30) und die Verbuchung (0x496f00). Ohne Grafik und
// ohne Rennsimulation: der Aufrufer füllt je Physikschritt einen StyleFrame. Regeln, Konstanten und Belege:
// docs/module-garage.md, "Style-Punkte".
#include <cstdint>
#include <utility>
#include <vector>

#include "assets/style_rewards.h"
#include "core/math.h"

namespace nfsu {

class Career;
class ChunkFile;

// Zeile einer Stil-Beschreibung (Chunk 0x34a07 in GLOBALB, 0x20 Byte je Zeile).
struct StyleItemDesc {
    uint32_t name = 0;        // +0: Sprachtext
    bool continuous = false;  // +6: läuft über die Zeit, sonst einmalig je Auslösung
    uint8_t modes = 0;        // +7: Rennarten, in denen der Posten gilt (StyleMode)
    float min_time = 0;       // +8: Mindestdauer in s (Drift-Meilensteine: Punkteschwelle)
    float abort_time = 0;     // +0xc: Ende nach so langer Pause
    float limit = 0;          // +0x10: Rohsumme, ab der der Posten gilt
    float cap = 0;            // +0x14: Deckel, 0 = keiner
    float rate = 0;           // +0x18: Punkte je s (einmalig: je Auslösung) und Stärke
    int max_level = 1;        // +0x1c
    int level_step = 0;       // +0x1d: so steigt die Stufe je Gutschrift
    int max_count = -1;       // +0x1e: höchstens so oft je Rennen, -1 unbegrenzt
};
constexpr int kStyleItems = 31;
// Zeile row der Stil-Beschreibungen. Wirft, wenn der Chunk fehlt.
StyleItemDesc load_style_item(const ChunkFile& globalb, int row);
std::vector<StyleItemDesc> load_style_items(const ChunkFile& globalb);  // alle kStyleItems Zeilen

// Posten nach ihrer Zeile in der Tabelle. 21, 23 und 24 haben keine Rennart und kommen nie vor.
namespace style_item {
enum : int {
    kDrift = 0,  // führt game/drift_scoring, zählt nicht zur Stil-Summe
    kBonusZone = 1,
    kWallImpact = 2,
    kChainedDrift = 3,
    kFirstMilestone = 4,  // 4..10
    kPowerslide = 11,
    kHangTime = 12,
    kVictory = 13,
    kNosPurge = 14,
    kHitTraffic = 15,
    kLeadLap = 16,
    kCleanSection = 17,
    kCleanLap = 18,
    kCleanRace = 19,
    kShortcut = 20,
    kNearMiss = 22,
    kFullSpin = 25,  // "360"
    kDrafting = 26,
    kTimeBonus = 27,
    kHeadStart = 28,
    kTotaled = 29,
    kBlownEngine = 30,
};
}  // namespace style_item

// Bit der Rennart in StyleItemDesc::modes (0x4367e0).
enum class StyleMode : uint8_t { Circuit = 1, Drag = 2, Drift = 4, Sprint = 8 };

constexpr int kShortcutZone = 9;  // Zonentyp der Abkürzungen (0x43fb50)

// Ein anderes Auto (Gegner oder Verkehr) für Windschatten und knappe Vorbeifahrten.
struct StyleCar {
    int id = 0;  // bleibt für dasselbe Auto gleich
    Vec3 position, velocity, forward;
    float half_length = 2.3f, half_width = 1.0f;
};

// Stand des Spielers in einem Physikschritt.
struct StyleFrame {
    float dt = 0;
    double now = 0;  // Uhr in s, steigt auch im Countdown

    StyleCar car;             // eigenes Auto (id ohne Bedeutung)
    float speed = 0;          // car+0x3d4
    float forward_speed = 0;  // car+0x3d0
    float slip = 0;           // rad, Blickrichtung minus Fahrtrichtung
    float yaw_rate = 0;       // rad/s
    float heading = 0;        // rad
    float up_z = 1;           // car+0xb8
    float height = 0;         // m über dem Boden, 0 im Stand
    int wheels_on_ground = 4;

    bool running = false;  // Rennen läuft (Spielzustand 4)
    double race_time = 0;
    int racers = 1;       // Fahrer des Rennens
    int position = 1;     // Platz, im Drift der Rang der Wertung
    int checkpoint = -1;  // höchster erreichter Abschnitt (racer+6)
    int lap = 0;          // höchste abgeschlossene Runde (racer+9)

    float impact = 0;          // größter Stoß des Schritts (0 = keiner)
    float car_impact = 0;      // davon gegen ein Auto (Gegner oder Verkehr)
    float traffic_impact = 0;  // davon gegen den Verkehr
    int shortcut = -1;         // Nummer der Abkürzungszone unter dem Auto, -1 = keine
    bool purge = false;        // Nitrotaste vor dem Start mit Nitro im Tank (0x431c0f)
    std::vector<StyleCar> others;

    // Nur im Drift, aus game/drift_scoring.
    struct Drift {
        bool valid = false;    // laufende Drift zählt (Posten 0 im Zustand 0)
        bool gaining = false;  // sie bekommt in diesem Schritt Punkte
        float current = 0;     // ihre Punkte
        int bonus = 1;         // Bonusbelag-Faktor (DriftManager+0x14)
        float hit = 0;         // Stoß über 5, der die Drift bricht
        bool wall = false;     // davon gegen die Strecke (Kollisionsart 3)
    } drift;
};

// Zielankunft oder Ausscheiden des Spielers.
struct StyleFinish {
    int checkpoint = -1;
    int lap = 0;
    int lap_target = 1;
    int place = 0;  // im Drift der Rang der Wertung
    int racers = 1;
    double finish_time = 0;
    float time_limit = 0;  // Zeitfahrt, 0 = keins
    int retired = 0;       // Drag: 6 Motorschaden, 7 Totalschaden
};

// Meldung für die Anzeige (0x4a85e0): ein Posten läuft, wurde gutgeschrieben oder ist verfallen.
struct StyleNotice {
    int item = 0;
    uint32_t name = 0;
    float points = 0;
    int level = 1;
    bool continuous = false;
    bool dropped = false;
    bool banked = false;
};

// Zeile der Abrechnung nach dem Rennen (0x49f8b0).
struct StyleLine {
    int item = 0;
    uint32_t name = 0;
    int points = 0;
};

// Windschatten eines Autos auf ein anderes (0x426300), 0..1.
float style_draft(Vec3 self, const StyleCar& other);
// Abstand der Grundflächen zweier Autos in der Ebene, 0 bei Berührung.
float style_gap(const StyleCar& a, const StyleCar& b);

class StylePoints {
public:
    StylePoints(std::vector<StyleItemDesc> items, StyleMode mode);

    // Ein Physikschritt, auch vor dem Start.
    void update(const StyleFrame& f);
    // Das Auto wurde zurückgesetzt: ein laufender Sprung, eine Drehung und eine Vorbeifahrt zählen nicht mehr.
    // Eigene Regel, damit ein Sturz durch die Welt kein "Hang Time" ist.
    void car_reset();
    // Zielankunft bzw. Ausscheiden, einmal. Danach ändert sich nichts mehr.
    void finish(const StyleFinish& f);

    int total() const { return total_; }  // Stil-Summe (Spieler+0x9dc)
    bool finished() const { return finished_; }
    int points(int item) const;  // gutgeschrieben je Posten
    std::vector<StyleLine> lines() const;
    // Meldungen seit dem letzten Aufruf, je Posten die neueste.
    std::vector<StyleNotice> take_notices();
    // Text of the milestone (items 4 to 10) the running drift has reached since the last call, 0 = none. The display
    // shows it on its own (0x43ef30 -> 0x4a7c80), also when the item itself no longer counts.
    uint32_t take_milestone() { return std::exchange(milestone_text_, 0u); }

private:
    enum State { kValid = 0, kRunning = 1, kReady = 2, kBanked = 3, kDropped = 4 };
    struct Item {
        int state = kReady;
        int level = 1;
        int count = 0;
        float current = 0, acc = 0, total = 0, strength = 0;
        double last = -1e9, start = 0;
    };

    bool enabled(int item) const;
    void trigger(int item, float strength);
    void reset_level(int item);
    void bank(Item& it);
    void drop(Item& it);
    void rearm(int item);
    float step(int item, float dt);
    void note(int item);
    void tick(float dt);
    void recount();

    void collisions(const StyleFrame& f);
    void sections(int checkpoint, int lap, bool leading);
    void air_and_slide(const StyleFrame& f);
    void spin(const StyleFrame& f);
    void near_miss(const StyleFrame& f);
    void drift_extras(const StyleFrame& f);

    std::vector<StyleItemDesc> desc_;
    uint8_t mode_;
    std::vector<Item> items_;
    std::vector<StyleNotice> notices_;
    int total_ = 0;
    double now_ = 0;
    bool finished_ = false;

    // MiscStyleManager +8..+0x10, +0x24
    bool clean_section_ = true, clean_lap_ = true, clean_race_ = true;
    double collision_time_ = -1e9;
    // Bei LOS steht der höchste Abschnitt ohne Überfahrt auf 0 (0x434b50), das ist noch kein Abschnitt.
    int checkpoint_ = 0, lap_ = 0;
    int spin_stage_ = 0;
    float spin_from_ = 0;  // Grad
    int miss_car_ = -1;    // Auto, an dem gerade knapp vorbeigefahren wird
    int touched_car_ = -1;
    std::vector<int> shortcuts_;
    // DriftManager +0x58, +0x5c
    int milestone_ = 0;
    uint32_t milestone_text_ = 0;
    float slip_peak_ = 0;
};

// Gutschrift im Profil (0x496f00): floor(max(1, Ruf)) mal Stil-Summe, nur wenn größer 0. Ruf ist die Sternwertung
// des Autos (0x5a05b0), die der Nachbau noch nicht rechnet.
int style_award(int total, float reputation = 1.0f);

// Schreibt points gut und liefert die dadurch neu erreichten Zeilen der Belohnungstabelle (0x4aa970).
std::vector<StyleReward> book_style_points(Career& career, const std::vector<StyleReward>& rewards, int points);

}  // namespace nfsu
