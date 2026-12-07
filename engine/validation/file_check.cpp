#include "validation/file_check.h"

#include <cmath>
#include <exception>
#include <unordered_set>

#include "assets/chunk.h"
#include "assets/chunk_ids.h"
#include "assets/jdlz.h"
#include "assets/scenery.h"
#include "assets/solid.h"
#include "assets/texture_pack.h"
#include "assets/track.h"
#include "core/file.h"
#include "core/hash.h"
#include "validation/inventory.h"

namespace nfsu::validation {
namespace {

// Zahlen aus Caliko06, gegen die eine Datei geprüft wird (Pfad kleingeschrieben).
struct Expectation {
    const char* path;
    size_t textures;  // 0 = nicht prüfen
    size_t solids;
    size_t sections;
    const char* source;
};
constexpr Expectation kExpectations[] = {
    {"cars/rx7/textures.bin", 112, 0, 0, "Caliko06 docs/re/car_assets.md Zeile 16"},
    {"cars/rx7/geometry.bin", 0, 399, 0, "Caliko06 docs/re/car_assets.md (399 Solids)"},
    {"cars/textures.bin", 353, 0, 0, "Caliko06 docs/re/car_assets.md Zeile 13"},
    {"cars/wheels/geometry.bin", 0, 1476, 0, "Caliko06 docs/re/car_assets.md Zeile 12"},
    {"cars/wheels/textures.bin", 84, 0, 0, "Caliko06 docs/re/car_assets.md Zeile 12"},
    {"tracks/streaml1ra.bun", 0, 0, 423, "Caliko06 docs/re/track.md Abschnitt \"Answer\""},
};

// Routenknoten je Strecke: 0x34149 hat 200..2000 Byte = 10..100 Knoten (Caliko06 docs/re/assets.md, Zeile 0x00034149).
constexpr size_t kMinRouteNodes = 10, kMaxRouteNodes = 100;

void add(FileCheck& r, Severity s, std::string msg) {
    r.issues.push_back({s, std::move(msg)});
}

template <typename Fn>
void guarded(FileCheck& r, const char* what, Fn&& fn) {
    try {
        fn();
    } catch (const std::exception& e) {
        add(r, Severity::Error, std::string(what) + ": " + e.what());
    }
}

void check_textures(const ChunkFile& file, FileCheck& r) {
    const std::vector<TextureImage> tex = load_texture_packs(file);
    r.textures = tex.size();
    for (const TextureImage& t : tex) r.texture_hashes.push_back(t.hash);
    size_t bad_size = 0, bad_hash = 0, empty = 0;
    for (const TextureImage& t : tex) {
        if (t.width == 0 || t.height == 0)
            ++empty;
        else if (t.pixels.size() != mip_chain_bytes(t.format, t.width, t.height, t.mip_count))
            ++bad_size;
        // Namensfeld 0x18 Byte: nur ungekürzte Namen lassen sich gegen den Hash prüfen (docs/xp-build.md "Befund").
        if (t.name.size() < 0x17 && string_hash(t.name) != t.hash) ++bad_hash;
    }
    if (bad_size)
        add(r, Severity::Error, std::to_string(bad_size) + " Texturen: Pixelbytes passen nicht zur Mip-Kette");
    if (bad_hash) add(r, Severity::Error, std::to_string(bad_hash) + " Texturen: Hash != string_hash(Name)");
    if (empty) add(r, Severity::Warning, std::to_string(empty) + " Texturen mit Breite oder Höhe 0");
}

// Liefert die Hashes aller Solids, damit die Sektionsprüfung Modellslots auflösen kann.
std::unordered_set<uint32_t> check_solids(const ChunkFile& file, FileCheck& r) {
    const std::vector<Solid> solids = load_solids(file);
    r.solids = solids.size();
    std::unordered_set<uint32_t> hashes;
    size_t bad_vb = 0, bad_index = 0, bad_slot = 0, bad_hash = 0, empty = 0;
    std::map<uint32_t, size_t> strides;
    for (const Solid& s : solids) {
        hashes.insert(s.hash);
        if (s.name.size() < 0x1b && string_hash(s.name) != s.hash) ++bad_hash;
        if (s.vertex_count == 0) {
            ++empty;
            continue;
        }
        ++strides[s.vertex_stride];
        if (s.vertices.size() != size_t(s.vertex_count) * s.vertex_stride) ++bad_vb;
        for (uint16_t i : s.indices)
            if (i >= s.vertex_count) {
                ++bad_index;
                break;
            }
        for (const MeshGroup& g : s.groups)
            if (g.texture_slot >= s.texture_hashes.size()) ++bad_slot;
    }
    if (bad_hash) add(r, Severity::Error, std::to_string(bad_hash) + " Solids: Hash != string_hash(Name)");
    if (bad_vb) add(r, Severity::Error, std::to_string(bad_vb) + " Solids: Vertexbytes != Vertexzahl * Stride");
    if (bad_index) add(r, Severity::Error, std::to_string(bad_index) + " Solids: Index >= Vertexzahl");
    if (bad_slot)
        add(r, Severity::Error, std::to_string(bad_slot) + " Zeichengruppen: Texturslot außerhalb der Tabelle");
    if (empty) add(r, Severity::Info, std::to_string(empty) + " Solids ohne Vertices (Platzhalter)");
    for (const auto& [stride, n] : strides)
        if (stride != 24 && stride != 36)
            add(r, Severity::Warning,
                std::to_string(n) + " Solids mit Vertex-Stride " + std::to_string(stride) +
                    " (gfx/model kennt nur 24 und 36)");
    return hashes;
}

bool is_finite(const Mat4& m) {
    for (const auto& row : m.m)
        for (float v : row)
            if (!std::isfinite(v)) return false;
    return true;
}

void check_sections(const ChunkFile& file, FileCheck& r, const std::unordered_set<uint32_t>& solids) {
    const std::vector<ScenerySection> sections = load_scenery_sections(file);
    r.sections = sections.size();
    size_t bad_slot = 0, unresolved = 0, bad_matrix = 0;
    for (const ScenerySection& sec : sections) {
        for (const ScenePlacement& p : sec.placements) {
            ++r.placements;
            if (p.slot >= sec.slots.size()) {
                ++bad_slot;
                continue;
            }
            if (!solids.count(sec.slots[p.slot].best_hash())) ++unresolved;
            if (!is_finite(p.world)) ++bad_matrix;
        }
    }
    if (bad_slot)
        add(r, Severity::Error, std::to_string(bad_slot) + " Platzierungen: Modellslot außerhalb der Tabelle");
    if (bad_matrix) add(r, Severity::Error, std::to_string(bad_matrix) + " Platzierungen: Matrix nicht endlich");
    if (unresolved)
        add(r, Severity::Warning,
            std::to_string(unresolved) + " Platzierungen: bestes Solid des Slots nicht in derselben Datei");
}

void check_route(const std::string& game_dir, const std::string& rel, const ChunkFile& file, FileCheck& r) {
    r.route_nodes = load_track_path(file).size();
    if (r.route_nodes < kMinRouteNodes || r.route_nodes > kMaxRouteNodes)
        add(r, Severity::Warning,
            std::to_string(r.route_nodes) + " Routenknoten, erwartet 10..100 (Caliko06 assets.md 0x34149)");
    const std::string name = rel.substr(rel.find_last_of('/') + 1);
    if (to_lower(name).compare(0, 6, "trackb") != 0) return;
    const std::string id = name.substr(6, name.size() - 6 - 4);
    const TrackFiles t = resolve_track(game_dir, id);
    if (t.stream_size == 0)
        add(r, Severity::Error, "Chunk 0x34108 (Größe der STREAM-Datei) fehlt");
    else if (t.stream.empty())
        add(r, Severity::Warning,
            "keine STREAM*.BUN mit " + std::to_string(t.stream_size) +
                " Byte (0x34108) in Tracks, Kopie unvollständig?");
}

}  // namespace

const char* severity_name(Severity s) {
    switch (s) {
        case Severity::Error:
            return "fehler";
        case Severity::Warning:
            return "warnung";
        default:
            return "info";
    }
}

Severity severity_from_name(const std::string& s) {
    if (s == "fehler") return Severity::Error;
    if (s == "warnung") return Severity::Warning;
    return Severity::Info;
}

bool FileCheck::ok() const {
    for (const Issue& i : issues)
        if (i.severity == Severity::Error) return false;
    return true;
}

FileCheck check_chunk_file(const std::string& game_dir, const std::string& rel) {
    FileCheck r;
    r.path = rel;
    std::vector<uint8_t> raw;
    try {
        raw = read_file(path_join(game_dir, rel));
    } catch (const std::exception& e) {
        add(r, Severity::Error, std::string("Lesen: ") + e.what());
        return r;
    }
    r.size = raw.size();
    if (raw.empty()) {
        // Im Original ebenfalls 0 Byte: FRONTA.BUN, INGAMEA.BUN, CHARACTERSA.BIN, STREAML1RA_1001..1109.BUN
        // (Caliko06 census/game_files.json, Feld size).
        add(r, Severity::Info, "leere Datei (0 Byte)");
        return r;
    }
    // Support/EReg.bin beginnt mit "CWS" (zlib-gepacktes Flash der EA-Registrierung), kein Chunk-Format.
    if (raw.size() >= 3 && (raw[0] == 'C' || raw[0] == 'F') && raw[1] == 'W' && raw[2] == 'S') {
        add(r, Severity::Info, "kein Chunk-Format (Flash-Datei, Kennung CWS/FWS), übersprungen");
        return r;
    }

    ChunkFile file;
    try {
        const ByteView view(raw.data(), raw.size());
        r.compressed = is_jdlz(view);
        if (r.compressed) raw = jdlz_decompress(view);
        r.unpacked = raw.size();
        file = ChunkFile::from_bytes(std::move(raw), rel);
    } catch (const std::exception& e) {
        add(r, Severity::Error, std::string("JDLZ: ") + e.what());
        return r;
    }

    guarded(r, "Chunk-Baum", [&] {
        file.walk([&](const Chunk& c, int depth) {
            ++r.chunks;
            ++r.chunk_ids[c.id];
            if (depth > r.max_depth) r.max_depth = depth;
        });
    });
    if (r.chunks == 0 && r.issues.empty()) add(r, Severity::Warning, "keine Chunks");

    if (r.chunk_ids.count(chunk_id::TexturePack))
        guarded(r, "Texturen (texture_pack)", [&] { check_textures(file, r); });
    std::unordered_set<uint32_t> solid_hashes;
    if (r.chunk_ids.count(chunk_id::Solid)) guarded(r, "Solids (solid)", [&] { solid_hashes = check_solids(file, r); });
    if (r.chunk_ids.count(chunk_id::ScenerySection))
        guarded(r, "Sektionen (scenery)", [&] { check_sections(file, r, solid_hashes); });
    if (r.chunk_ids.count(chunk_id::TrackPathNodes))
        guarded(r, "Route (track)", [&] { check_route(game_dir, rel, file, r); });

    const std::string key = to_lower(rel);
    for (const Expectation& e : kExpectations) {
        if (key != e.path) continue;
        auto expect = [&](const char* what, size_t want, size_t got) {
            if (want && want != got)
                add(r, Severity::Error,
                    std::string(what) + ": " + std::to_string(got) + ", erwartet " + std::to_string(want) + " (" +
                        e.source + ")");
        };
        expect("Texturen", e.textures, r.textures);
        expect("Solids", e.solids, r.solids);
        expect("Sektionen", e.sections, r.sections);
    }
    return r;
}

}  // namespace nfsu::validation
