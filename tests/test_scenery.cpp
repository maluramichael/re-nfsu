// Stadt-Sektionen und Route gegen echte Dateien (Tracks/STREAML1RA.BUN, Tracks/TRACKB1001.lzc).
#include <cmath>
#include <string>

#include "assets/chunk.h"
#include "assets/scenery.h"
#include "assets/solid.h"
#include "assets/track.h"
#include "check.h"
#include "core/file.h"

using namespace nfsu;
using nfsu::test::check;

NFSU_TEST_DATA(scenery_streaml1ra) {
    const std::string path = path_join(game_dir, "Tracks/STREAML1RA.BUN");
    if (!file_exists(path)) {
        check(false, "Datei fehlt: Tracks/STREAML1RA.BUN");
        return;
    }
    const std::vector<ScenerySection> sections = load_scenery_sections(ChunkFile::load(path));
    // Caliko06 track.md: 423 Sektionen 0x80034100 in STREAML1RA.BUN.
    check(sections.size() == 423, "STREAML1RA: " + std::to_string(sections.size()) + " Sektionen (erwartet 423)");
    size_t placements = 0, bad_slot = 0, bad_matrix = 0;
    for (const ScenerySection& s : sections) {
        for (const ScenePlacement& p : s.placements) {
            ++placements;
            if (p.slot >= s.slots.size()) ++bad_slot;
            for (int r = 0; r < 3; ++r) {
                const float len = std::sqrt(p.world.m[r][0] * p.world.m[r][0] + p.world.m[r][1] * p.world.m[r][1] +
                                            p.world.m[r][2] * p.world.m[r][2]);
                // Zeilen dürfen skaliert sein (etwa 5.000 Platzierungen mit Länge != 1, 3 Zeilen sind flach).
                if (!(len >= 0.0f && len < 20.0f)) ++bad_matrix;
            }
        }
    }
    check(placements > 10000, "STREAML1RA: " + std::to_string(placements) + " Platzierungen");
    check(bad_slot == 0, "STREAML1RA: Slotindex gültig (" + std::to_string(bad_slot) + " falsch)");
    check(bad_matrix == 0, "STREAML1RA: Matrixzeilen endlich und unter 20 (" + std::to_string(bad_matrix) + " falsch)");
}

NFSU_TEST_DATA(track_path_1001) {
    const std::vector<Vec3> nodes = load_track_path(ChunkFile::load(path_join(game_dir, "Tracks/TRACKB1001.lzc")));
    // Caliko06 track.md: 22..100 Knoten je Route.
    check(nodes.size() >= 22 && nodes.size() <= 100, "TRACKB1001: " + std::to_string(nodes.size()) + " Routenknoten");
}

NFSU_TEST_DATA(solids_streaml1ra) {
    // Solid-Köpfe liegen hier oft hinter 0x11-Füllung (16-Byte-Ausrichtung), siehe solid.cpp.
    const std::vector<Solid> solids = load_solids(ChunkFile::load(path_join(game_dir, "Tracks/STREAML1RA.BUN")));
    size_t stride24 = 0, bad_tex = 0;
    for (const Solid& s : solids) {
        if (s.vertex_stride == 24) ++stride24;
        for (const MeshGroup& g : s.groups)
            if (g.texture_slot >= s.texture_hashes.size()) ++bad_tex;
    }
    check(solids.size() > 4000, "STREAML1RA: " + std::to_string(solids.size()) + " Solids, davon " +
                                    std::to_string(stride24) + " mit 24-Byte-Vertex");
    check(bad_tex == 0, "STREAML1RA: Texturslots gültig (" + std::to_string(bad_tex) + " falsch)");
}
