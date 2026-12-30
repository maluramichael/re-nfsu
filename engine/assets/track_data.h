#pragma once
// Renndaten einer Strecke (TRACKB<id>.lzc), Streckenliste (GLOBALB) und Karriere-Events (FrontB).
// Nur Datenstrukturen und Leser, keine Spiellogik (die liegt in game/route, game/race).
//
// Belegt (V) heißt: Feld wird vom genannten Code in Speed.exe gelesen oder von Caliko06 doppelt belegt.
// Abgeleitet (I) heißt: aus den Dateien erschlossen, kein Code gelesen. U heißt: Bedeutung offen.
#include <cstdint>
#include <string>
#include <vector>

#include "assets/chunk.h"
#include "assets/sound_spheres.h"
#include "core/math.h"

namespace nfsu {

// Eintrag der Routentabelle 0x34148 (0x28 Byte). Quelle: Caliko06 docs/re/track.md "Structures",
// Dekompilat TrackPath__BuildSplines 0x4432a0, TrackPath__UpdateCursor 0x443a10, TrackPath__NeighbourNodes 0x443920.
struct RoutePath {
    bool closed = false;        // +1 u8: Rundkurs (V 0x443920, 0x443d60; 1001..1008 = 1, 1102..1109 = 0)
    int16_t first_node = 0;     // +2 s16: erster Knoten (V 0x443630)
    int16_t end_node = 0;       // +4 s16: Ende, exklusiv (V 0x443630)
    int16_t spline_points = 0;  // +6 s16: Punkte des Splines (V 0x4432a0)
    float distance_offset = 0;  // +8 f32: Strecke = t * scale + offset (V 0x443a10)
    float length = 0;           // +0xc f32: Länge in Metern (V 0x4432a0 kopiert sie in den Manager)
    float distance_scale = 1;   // +0x10 f32 (V 0x443a10)
};

// Routenknoten 0x34149 (0x14 Byte).
struct RouteNode {
    float x = 0, y = 0;    // +0/+4 f32 (V track.md, 0x443630)
    uint8_t path = 0;      // +8 u8 Index in die Routentabelle (V 0x443920, 0x443a10)
    uint8_t unknown9 = 0;  // +9 U
    int16_t links[3] = {-1, -1,
                        -1};  // +0xa/+0xc/+0xe s16: weitere Nachbarknoten, -1 = keiner (V 0x443a10, Schleife 10..0xe)
    float distance = 0;       // +0x10 f32: Strecke ab Routenanfang in Metern (V 0x4437e0 liest +0x10 als Strecke;
                              // I aus TRACKB1001: steigt monoton bis 4376, der Abschlussknoten eines Rundkurses hat 0)
};

// Zonentypen 0x3414a +0. Quelle: Caliko06 track.md "Zones", Dekompilat 0x430e00, 0x427ed0, 0x444870.
enum ZoneType : int32_t {
    ZoneNoWrongWay = 0,      // V 0x430e00: in dieser Zone gibt es keine Falschfahrt
    ZoneDirection = 1,       // V 0x430e00: Fahrtrichtung der Zone ersetzt die Routenrichtung
    ZoneReset = 2,           // V 0x427ed0: Auto wird zurückgesetzt (z unter z_limit, 0 = immer)
    ZoneResetToTarget = 3,   // V 0x427ed0: Auto wird auf target/direction gesetzt
    ZoneTrafficDensity = 4,  // V 0x59b670, 0x59b6a0: Abstände beim Nachsetzen des Verkehrs
    ZoneTunnel = 5,          // 0x5383aa, 0x52b2d0: sound of a tunnel
    ZoneStreaming = 10,      // V track.md: Streaming-Grenzen (0x444870)
};

// Zone 0x3414a (0xb4 Byte).
struct TrackZone {
    int32_t type = 0;                  // +0 (V 0x4436d0, Zeilen sind nach Typ sortiert)
    float target_x = 0, target_y = 0;  // +4/+8 (V 0x427ed0)
    float dir_x = 0, dir_y = 0;        // +0xc/+0x10 (V 0x430e00, 0x427ed0)
    float z_limit = 0;                 // +0x14 (V 0x427ed0: 0 = immer, sonst nur unterhalb)
    int8_t selector = -1;              // +0x18 s8: -1 = immer, sonst Fahrtrichtung (V 0x4436d0 Vergleich;
                                       // I: Richtung, TRACKB1001 Zonen 21/22 tragen 1/0 mit Gegenrichtung)
    float route_distance[3] = {};      // +0x1c..+0x24 (I: Strecken auf der Route, 0x4435e0 spiegelt sie bei Rückwärts)
    float min_x = 0, min_y = 0, max_x = 0, max_y = 0;  // +0x28..+0x34 Hüllrechteck (V 0x4436d0)
    std::vector<Vec3> polygon;                         // +0x38 s32 Anzahl, +0x3c bis zu 8 xy-Paare (V 0x4436d0), z = 0
    int32_t tail[14] = {};  // +0x7c..+0xb4 roh (Streaming: +0x7c Grenz-id, +0x80 Strecken-ids, track.md)

    bool contains(float x, float y) const;  // Hüllrechteck, dann Punkt im Polygon (wie 0x4436d0)
    // Dichtezone (Typ 4): ab +0x7c sechs s32 = (min, max) Abstand in m für Verkehrsstufe 1, 2, 3.
    bool traffic_spacing(int level, float& min, float& max) const;
};

// Positionsmarker 0x34146 (0x30 Byte, Zeilen ab 16-Byte-Ausrichtung).
// Quelle: Caliko06 race_setup.md "Position markers", Dekompilat TrackPositionMarker_Load 0x441ed0,
// TrackMarker_Get 0x43fef0, Grid__GetStartPositions 0x422580.
struct TrackMarker {
    uint32_t name_hash = 0;  // +8 string_hash des Namens (V 0x43fef0)
    int32_t ordinal = 0;     // +0xc ganzzahlig (V 0x422661)
    Vec3 position;           // +0x10 f32 xyz (V 0x422580)
    uint16_t angle = 0;      // +0x20 u16, volle Drehung 65536 (V 0x422580 übernimmt es als Startwinkel)

    // Blickrichtung in der x/y-Ebene: atan2(y, x) = angle * 2pi / 65536.
    // I: in TRACKB1001 zeigt ForwardStartingPosition (17,1 Grad) wie die Route am Start (Test track_markers_1001).
    float heading() const;
};

// Markernamen, die das Rennen sucht (Zeichenketten aus Speed.exe 0x434837..0x4349aa und 0x4225b3/0x4225d3).
namespace marker_name {
constexpr const char* ForwardStartingPosition = "ForwardStartingPosition";
constexpr const char* BackwardStartingPosition = "BackwardStartingPosition";
constexpr const char* ForwardStartLine = "ForwardStartLine";
constexpr const char* BackwardStartLine = "BackwardStartLine";
constexpr const char* ForwardFinishLine = "ForwardFinishLine";
constexpr const char* BackwardFinishLine = "BackwardFinishLine";
constexpr const char* SplitTimeBoundary1 = "SplitTimeBoundary1";
constexpr const char* SplitTimeBoundary2 = "SplitTimeBoundary2";
constexpr const char* SplitTimeBoundary3 = "SplitTimeBoundary3";
}  // namespace marker_name

// Alles Rennrelevante einer TRACKB-Datei.
struct TrackData {
    std::vector<RoutePath> paths;
    std::vector<RouteNode> nodes;
    std::vector<TrackZone> zones;
    std::vector<TrackMarker> markers;
    std::vector<SoundSphere> sound_spheres;

    // n-ter Marker mit diesem Namen in Dateireihenfolge (wie TrackMarker_Get 0x43fef0), sonst nullptr.
    const TrackMarker* marker(const std::string& name, int index = 0) const;
    // Marker mit diesem Namen und dieser Ordnungszahl +0xc (wie 0x434640 mit Auswahl != 0), sonst nullptr.
    const TrackMarker* marker_with_ordinal(const std::string& name, int ordinal) const;
    int marker_count(const std::string& name) const;  // TrackMarker_Count 0x43feb0
};

// Liest Route, Zonen und Marker. Wirft, wenn die Route fehlt oder Felder nicht zusammenpassen.
TrackData load_track_data(const ChunkFile& trackb);

// Zeile der Streckenliste 0x34201 (0xfc Byte) aus Global/GLOBALB.BUN.
// Quelle: Caliko06 race_setup.md "Track catalog" (TrackRow_FindById 0x441fe0, Lader 0x442040), traffic.md.
struct TrackInfo {
    std::string name;              // +0x00 char[0x20], etwa "CT1 - Market St." (I)
    std::string directory;         // +0x20 char[0x20], "Location1\Track_1001" (I)
    std::string region;            // +0x40 char[8], "L1RA" = STREAML1RA.BUN (I, 0x4496a0 baut TRACKS\STREAM%s.BUN)
    std::string region_directory;  // +0x48 char[0x20] (I)
    bool open = false;       // +0x69 u8: offene Route (Sprint, Drag) (V 0x4b4ac5 schreibt 0x78a318, 0x434810 liest es)
    int16_t id = 0;          // +0x6c s16 (V 0x441fe0)
    uint32_t mode_bits = 0;  // +0x74 u32 roh (U: 0x71 Rundkurs, 0x24 Sprint, 0x02 Drag, 0x08 Drift)
    int16_t ai_start_section[8] = {};  // +0xa8 s16[Richtung * 4 + Fahrzeugklasse], -1 = automatisch (V 0x435d30)
    int8_t traffic_count[8] = {};      // +0xc0 s8[2 * Stufe + Richtung] (V traffic.md, 0x4b3ac0)
    // Verkehr bei der Startaufstellung, je Richtung (0x59aa60, 0x5991a0).
    bool traffic_no_start_gap[2] = {};  // +0xc8: Sperrzone am Start entfällt
    float traffic_start_gap[2] = {};    // +0xcc: so weit muss er vom Startplatz weg sein (m)
    float traffic_spacing[2] = {};      // +0xd4: Abstand der Autos bei der Aufstellung (m)
    std::string display_name;           // +0xdc char[0x20] (I, gleich +0)
    // Rekorde für die Magazine je Richtung (0x4aa0d9, 0 = vorwärts): beste Runde in ms (+0x80, +0x7c) und
    // Driftpunkte (+0x88, +0x84).
    double record_lap_ms[2] = {};
    int32_t record_drift[2] = {};

    // Pfad der Renndatei relativ zum Spielverzeichnis (0x449760 lädt TRACKS/TRACKB<id>.LZC).
    std::string trackb_path() const;
};

std::vector<TrackInfo> load_track_infos(const ChunkFile& globalb);
const TrackInfo* find_track(const std::vector<TrackInfo>& tracks, int id);

// Karriere-Event 0x34a02 (0x14c Byte) aus FrontEnd/FrontB.lzc.
// Quelle: Caliko06 race_setup.md "Career definitions", tools/re/events.py (Feldtabelle), 0x5a2350, 0x4b5df0.
struct CareerStage {
    int16_t track = 0;    // +0 u16 Strecken-id
    uint8_t laps = 0;     // +2
    uint8_t reverse = 0;  // +3 Richtung, 0 = vorwärts
};
struct CareerOpponent {
    std::string name;          // +0 char[8]
    uint32_t preset_hash = 0;  // +0xc
    int16_t skill[3] = {};     // +0x10 je Schwierigkeit
    int16_t rating = -1;       // +0x16, -1 = automatisch
    uint8_t aggression = 0;    // +0x18, 0..2
};
// Belohnung eines Events (+0x38, fünf Plätze zu 12 Byte, Anzahl +0x74; Career::WinEvent 0x5a0dc0).
struct CareerReward {
    uint32_t kind = 0;
    uint32_t value = 0;
    uint32_t arg = 0;
};
// Felder nach Caliko06 race_setup.md "Career definitions", rivals.md 1.1 und den dort genannten Funktionen
// (Career::StartRaceFromEvent 0x4b5df0, ArePrerequisitesDone 0x5a0fc0, WinEvent 0x5a0dc0, Briefing 0x4c5680).
struct CareerEvent {
    uint32_t id = 0;    // +0, nicht lückenlos: 0..113 ohne 85, dazu 120..122
    uint32_t kind = 0;  // +4: 0 normal, 1 Turnier, 2 Junkman, 3 Samantha, 4 Finale, 5, 6 Rangliste, 8 Safety Race
    uint32_t mode = 0;  // +8 Karriere-Rennart: 0 Circuit, 1 Drag, 2 Sprint, 3 Drift, 4 Time-Trial, 5 Knockout
    uint32_t required_stars = 0;                      // +0x18 Turniere: Rufsterne des Autos
    int16_t url_category = -1;                        // +0x34 Kategorie der Rangliste (Art 6), 0..3
    int16_t url_rank = 100;                           // +0x36 Platz, den der Sieg in der Rangliste bringt
    float time_limit[3] = {};                         // +0x1c je Schwierigkeit (Time-Trial, Sekunden vermutet)
    float purse[3] = {};                              // +0x28 Preisgeld je Schwierigkeit (leicht, mittel, schwer)
    std::vector<CareerReward> rewards;                // +0x38, Anzahl +0x74
    std::vector<CareerStage> stages;                  // +0x78 acht Plätze, +0x98 Anzahl
    std::vector<int16_t> prerequisites;               // +0x9c sechs Plätze, Anzahl +0xaa
    uint16_t prerequisite_rule = 0;                   // +0xa8: 0 alle, 1 mindestens eine
    std::string movie_before, movie_lost, movie_won;  // +0xac, +0xb8, +0xc4 je char[12]
    uint32_t forced_car = 0;                          // +0xd0 Preset-Hash des Spielerautos (nur Event 0)
    std::vector<CareerOpponent> opponents;            // +0xd4 drei Zeilen 0x1c, +0x128 Anzahl
    float rubber_band = 1;                            // +0x12c Gummiband-Stärke
    uint32_t host = 0;                                // +0x130 Auftraggeber im Briefing (Hash), 0 = keiner
    // +0x134 Verkehrsstufe 0..3 (0x4b5df0 schreibt sie nach [0x78a2f0]; 0x4b3ac0 zählt damit die Autos). Das
    // Gummiband wählt seine Kurve nach demselben Wert (0x44c0e0).
    uint32_t traffic_level = 0;
    uint32_t start_position = 1;  // +0x138 Startplatz des Spielers
    float ai_factor[3] = {};      // +0x13c je Schwierigkeit
    // +0x148 row 0..2 of the pedal limits of the AI drivers (0x6b7c20). The same for every difficulty, 0x4b5f73.
    uint32_t pedal_limit_row = 2;
};

std::vector<CareerEvent> load_career_events(const ChunkFile& frontb);

// Preiszeile 0x34a01 (0x20 Byte, Lader 0x5a00a0): +0 Kategorie, +4/+8/+0xc Preis der Stufe 1..3, ab +0x10 Rufpunkte
// der Stufen 1..4 (game/car_reputation.h).
struct UpgradePrice {
    uint32_t category = 0;
    int price[3] = {};
    int points[4] = {};
};
std::vector<UpgradePrice> load_upgrade_prices(const ChunkFile& frontb);
// Event mit dieser id (nicht die Position im Vektor), nullptr wenn es sie nicht gibt.
const CareerEvent* find_career_event(const std::vector<CareerEvent>& events, uint32_t id);

}  // namespace nfsu
