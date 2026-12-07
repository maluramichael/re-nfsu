#pragma once
// Bestandsaufnahme einer Installation für die Validierung: welche Chunk-Dateien, Autos und Strecken es gibt,
// welche STREAM-Datei zu welcher Strecke gehört, und die Aufteilung der Arbeit auf parallele Instanzen.
#include <cstdint>
#include <string>
#include <vector>

#include "assets/chunk.h"

namespace nfsu::validation {

// Teil i von n (Kommandozeile --shard i/n, i ab 0).
struct Shard {
    int index = 0;
    int count = 1;
};

// "2/4" -> {2, 4}. Wirft bei ungültiger Angabe.
Shard parse_shard(const std::string& text);

// Arbeitsschritt k gehört Scheibe k mod n: verteilt schwere und leichte Schritte gleichmäßig.
inline bool in_shard(size_t item_index, const Shard& s) {
    return int(item_index % size_t(s.count)) == s.index;
}

// Ein Arbeitsschritt: kind ist file, car, track oder scenario; name die Datei, das Auto, die Strecken-Id
// oder der Name der Szenario-Datei ohne Endung, path bei Szenarien der volle Pfad.
struct WorkItem {
    std::string kind;
    std::string name;
    std::string path;
    std::string id() const { return kind + ":" + name; }
};

// Alle Chunk-Dateien (.BUN, .BIN, .lzc, ohne Groß/Klein-Unterschied) unter game_dir, relativ mit '/'
// und nach kleingeschriebenem Pfad sortiert. Dateien in Arbeit (*.part) zählen nicht.
std::vector<std::string> find_chunk_files(const std::string& game_dir);

// Unterordner von Cars mit GEOMETRY.BIN, sortiert.
std::vector<std::string> find_cars(const std::string& game_dir);

// Strecken-Ids aus Tracks/TRACKB<id>.lzc, sortiert.
std::vector<std::string> find_tracks(const std::string& game_dir);

// Chunk-Dateien, die filelist.txt der Installation nennt, die aber fehlen (unvollständige Kopie).
std::vector<std::string> listed_but_missing(const std::string& game_dir);

// Teilebibliotheken unter Cars (keine fahrbaren Autos). Caliko06 docs/re/car_assets.md Zeile 12:
// "Shared dirs: Cars/WHEELS, BRAKES, EXHAUST, PLATES".
bool is_part_library(const std::string& car);

// Dateien einer Strecke.
struct TrackFiles {
    std::string id;
    std::string trackb;          // Tracks/TRACKB<id>.lzc (absolut)
    std::string stream;          // Basis-STREAM*.BUN (absolut), leer wenn nicht gefunden
    std::string stream_overlay;  // STREAM<region>_<id>.BUN (absolut), leer wenn nicht vorhanden oder 0 Byte
    std::string textures;        // TEX<id>TRACK.BIN (absolut), leer wenn nicht vorhanden
    uint32_t stream_size = 0;    // Größe der Basis-STREAM-Datei laut TRACKB 0x34108
};

// Größe der Basis-STREAM-Datei aus Chunk 0x34108 (StreamSectionInfo, 12 Byte: u32 0x135e0, u32 Größe, u32 0).
// Quelle: Caliko06 docs/re/assets.md Tabelle "Chunk ids", Zeile 0x00034108 (0x581d4c0 = Größe von STREAML1RA.BUN).
// 0, wenn der Chunk fehlt.
uint32_t stream_size_from_trackb(const ChunkFile& trackb);

// Findet die STREAM-Datei einer Strecke über die Größe aus 0x34108 (nicht über den Namen: welche Region zu
// welcher Strecke gehört, legt Speed.exe 0x4496a0 fest, das Caliko06 track.md nur als "I" führt).
// Wirft, wenn TRACKB nicht lesbar ist; stream bleibt leer, wenn keine Datei passt.
TrackFiles resolve_track(const std::string& game_dir, const std::string& id);

// Kleinbuchstaben (ASCII), für Sortierung und Vergleiche von Dateinamen.
std::string to_lower(std::string s);

}  // namespace nfsu::validation
