#pragma once
// Bericht der Validierung: liest eine oder mehrere Ergebnisdateien (records.h) und schreibt report.json und
// report.html. Dieselbe Stelle dient dem Einzellauf und dem Zusammenführen paralleler Instanzen (--merge).
//
// Satztypen (Feld 0) und ihre Felder:
//   run    <scheibe> <spielverzeichnis> <startzeit>
//   begin  <schritt>                                  Schritt begonnen (Absturz = begin ohne end)
//   end    <schritt> <ok 0|1> <ms>
//   file   <pfad> <bytes> <jdlz 0|1> <entpackt> <chunks> <tiefe> <texturen> <solids> <sektionen> <platzierungen> <routenknoten> <ok 0|1>
//   ids    <pfad> <id>=<anzahl>,...                   Chunk-Ids der Datei (hex)
//   issue  <fehler|warnung|info> <schritt> <meldung>
//   shot   <schritt> <name> <bild relativ zum Bericht> <deckung %> <ms>
//   stat   <schritt> <schlüssel> <wert>
//   tex    <pfad> <hash>,...                         Texturen der Datei (hex), für die Suche nach fehlenden Texturen
//   missing <schritt> <hash> <name oder leer>          Textur eines gezeigten Teils in keinem geladenen Paket
//   done   <scheibe> <sekunden>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "validation/records.h"

namespace nfsu::validation {

struct Report {
    struct FileRow {
        std::string path;
        uint64_t size = 0, unpacked = 0;
        bool compressed = false, ok = true;
        uint64_t chunks = 0, depth = 0, textures = 0, solids = 0, sections = 0, placements = 0, route_nodes = 0;
    };
    struct Shot {
        std::string name, image;
        double coverage = 0, ms = 0;
    };
    struct Item {
        std::string id;
        bool ended = false, ok = false;
        double ms = 0;
        std::vector<Shot> shots;
        std::vector<std::pair<std::string, std::string>> stats;
    };
    struct IssueRow {
        std::string severity, item, message;
    };
    struct IdRow {
        uint64_t count = 0, files = 0;
    };
    struct MissingTexture {
        std::string item, name;
        uint32_t hash = 0;
    };
    struct Run {
        std::string shard, game_dir, started;
        bool done = false;
        double seconds = 0;
    };

    std::vector<Run> runs;
    std::vector<FileRow> files;
    std::vector<Item> items;  // in der Reihenfolge des ersten Auftretens
    std::vector<IssueRow> issues;
    std::map<uint32_t, IdRow> chunk_ids;
    std::vector<MissingTexture> missing_textures;
    std::map<uint32_t, std::vector<std::string>> texture_files;  // Hash -> Dateien, die ihn enthalten

    // Dateien, in denen eine Textur liegt (leer, wenn keine geprüfte Datei sie hat).
    std::vector<std::string> files_with_texture(uint32_t hash) const;

    // Nimmt die Sätze einer Ergebnisdatei auf (mehrfach aufrufbar zum Zusammenführen).
    void add(const std::vector<Record>& records);
    // Ergänzt Befunde für abgebrochene Schritte und Instanzen ohne Abschluss. Einmal nach allen add().
    void finish();

    size_t count_issues(const std::string& severity) const;
    size_t shot_count() const;

    std::string to_json() const;
    // Bildpfade relativ zum Ort der HTML-Datei. low_coverage: Prozent, unter denen ein Bild als leer markiert wird.
    std::string to_html(double low_coverage) const;

private:
    Item& item(const std::string& id);
};

// Deckung unter dieser Grenze (Prozent der Pixel, die nicht Hintergrund sind) gilt als leeres Bild.
constexpr double kLowCoveragePercent = 1.0;

// Text einer Datei schreiben (wirft bei Fehler).
void write_text_file(const std::string& path, const std::string& text);

}  // namespace nfsu::validation
