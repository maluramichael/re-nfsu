#pragma once
// Prüft eine Chunk-Datei mit allen vorhandenen Lesern (nur CPU, kein D3D) und sammelt Zahlen und Befunde.
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace nfsu::validation {

enum class Severity { Error, Warning, Info };

const char* severity_name(Severity s);   // "fehler", "warnung", "info"
Severity severity_from_name(const std::string& s);

struct Issue {
    Severity severity = Severity::Error;
    std::string message;
};

struct FileCheck {
    std::string path;           // relativ zur Installation, mit '/'
    uint64_t size = 0;          // Bytes auf der Platte
    bool compressed = false;    // JDLZ-gepackt (.lzc)
    uint64_t unpacked = 0;      // Bytes nach dem Entpacken
    size_t chunks = 0;          // alle Chunks im Baum
    int max_depth = 0;
    size_t textures = 0;
    size_t solids = 0;
    size_t sections = 0;
    size_t placements = 0;
    size_t route_nodes = 0;
    std::map<uint32_t, size_t> chunk_ids;  // id -> Anzahl in dieser Datei
    std::vector<uint32_t> texture_hashes;  // alle Texturen der Datei (für "wo liegt eine fehlende Textur")
    std::vector<Issue> issues;

    bool ok() const;
};

// Lädt game_dir/rel, läuft den Chunk-Baum ab und ruft je nach vorhandenen Chunk-Ids die Leser für Texturen,
// Solids, Stadt-Sektionen und Route auf. Jeder Leser läuft für sich, eine Ausnahme wird zum Befund und
// verdeckt die anderen nicht. Wirft nie.
FileCheck check_chunk_file(const std::string& game_dir, const std::string& rel);

}  // namespace nfsu::validation
