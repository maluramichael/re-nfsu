#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "assets/chunk.h"

namespace nfsu {

// Streaming-Daten einer Strecke aus TRACKB<id>: welche Blöcke der STREAM-Dateien es gibt und
// welche Sektionen an welcher Stelle der Stadt gebraucht werden.
// Quelle: Caliko06 docs/re/track.md (Abschnitte "Flow" 3 und 4, "Structures": Streamer, Boundary),
// docs/re/assets.md (0x34107, 0x34108, 0x34151..0x34154), Dekompilat StreamBoundaries_LoadChunk 0x446db0,
// StreamBoundaries__BuildDrawList 0x446400, StreamSections__SetTrack 0x4445c0.

// Zeile der Streamingtabelle (0x34107, 0x38 Byte je Zeile, 401 Zeilen in jeder TRACKB-Datei).
// Ein Block ist eine lückenlose Chunk-Folge in einer STREAM-Datei: Texturpakete, Solid-Pakete und
// keine, eine oder (Block 2499) viele Sektionen 0x80034100. Geprüft für alle 400 Blöcke von TRACKB1001.
struct StreamRow {
    std::string name;         // +0x00 char[8], "A1" = Sektion 101 (Buchstabe = id / 100, Zahl = id % 100)
    int16_t id = 0;           // +0x08
    bool preload = false;     // +0x0a, nur in der ersten Runde gewünscht (track.md Flow 3)
    uint32_t file_index = 0;  // +0x10: 1 = STREAM<region>.BUN, 2 = STREAM<region>_<strecke>.BUN (0x4496a0, 0x4445c0)
    uint32_t offset = 0;      // +0x14 Byte-Offset in der Datei
    uint32_t size = 0;        // +0x18 Bytes
};

// Sichtbereich: Grenzpolygon (0x34151, 0x8c Byte: +8 s16 id, +0xa s16 Eckenzahl, +0xc bis zu 16 f32-Paare x, y)
// mit der Liste der Sektionen, die von dort aus zu sehen sind (0x34152, 0x94 Byte: +8 s16 id,
// +0x10 s32 Anzahl, +0x14 s16 Sektions-ids). Beide Zeilen gehören über die id zusammen (0x446db0).
struct StreamBoundary {
    int16_t id = 0;
    std::vector<float> xy;          // Ecken x0, y0, x1, y1, ...
    std::vector<int16_t> sections;  // sichtbare Sektionen

    bool contains(float x, float y) const;
};

struct TrackStream {
    std::vector<StreamRow> rows;
    // In der Reihenfolge der 0x34152-Zeilen: diese Liste durchsucht StreamBoundaries__FindContaining 0x446fd0.
    std::vector<StreamBoundary> boundaries;
    // Immer gewünschte Sektionen der Strecke (0x34154, 0x20 Byte: +8 s32 Strecke, +0xc s32 Anzahl, +0x10 s16 ids[8]).
    // Für 1001 nur 2601: die Rennüberlagerung (Absperrungen, Startlinie) dieser Strecke.
    std::vector<int16_t> always;

    // Index in boundaries des ersten Polygons, das (x, y) enthält, sonst -1.
    int find_boundary(float x, float y) const;
};

// Liest 0x34107 und 0x80034150 aus einer TRACKB-Datei. track_id wählt die 0x34154-Zeile.
TrackStream load_track_stream(const ChunkFile& trackb, int track_id);

// Streckenbeschreibung (0x34201 in GLOBALB.BUN, 0xfc Byte je Strecke, 31 Strecken).
struct TrackInfo {
    std::string name;      // +0x00 char[0x20], z. B. "CT1 - Market St."
    std::string region;    // +0x40 char[8], z. B. "L1RA": Dateien TRACKS\STREAM<region>.BUN (Format 0x6c9b88)
    int16_t track_id = 0;  // +0x6c
    uint32_t sky_hash = 0; // +0x74, Name-Hash der TrackSkyInfo-Zeile 0x34202 (Annahme: gleicher Wert wie dort +4, PARKLAND)
};

std::vector<TrackInfo> load_track_infos(const ChunkFile& globalb);

}  // namespace nfsu
