// Prüft die Asset-Leser auf echten Spieldateien.
// Aufruf: nfsu_test.exe <Spielverzeichnis>   (z. B. .local/game mit Cars/RX7 und Tracks/TRACKB1001.lzc)
#include <cstdio>
#include <exception>
#include <string>

#include "assets/chunk.h"
#include "assets/solid.h"
#include "assets/texture_pack.h"
#include "core/file.h"
#include "core/hash.h"

using namespace nfsu;

namespace {

int g_failures = 0;

void check(bool ok, const std::string& what) {
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
    if (!ok) ++g_failures;
}

void test_hash() {
    // Aufeinanderfolgende LOD-Buchstaben ergeben aufeinanderfolgende Hashes (Caliko06 car_assets.md).
    check(string_hash("RX7_STYLE19_SPOILER_A") + 1 == string_hash("RX7_STYLE19_SPOILER_B"), "Hash: LOD A/B benachbart");
    check(string_hash("") == 0xFFFFFFFFu, "Hash: leer = Startwert");
    check(string_hash("a") == 0x40u, "Hash: ein Zeichen ((-1) * 33 + 97 = 64)");
}

size_t count_chunks(const ChunkFile& f) {
    size_t n = 0;
    f.walk([&](const Chunk&, int) { ++n; });  // wirft, wenn Kinder ihren Container nicht genau füllen
    return n;
}

void test_chunks(const std::string& game) {
    for (const char* rel : {"Cars/RX7/GEOMETRY.BIN", "Cars/RX7/TEXTURES.BIN", "Tracks/TRACKB1001.lzc"}) {
        const std::string path = path_join(game, rel);
        if (!file_exists(path)) {
            check(false, std::string("Datei fehlt: ") + rel);
            continue;
        }
        ChunkFile f = ChunkFile::load(path);
        const size_t n = count_chunks(f);
        check(n > 0, std::string(rel) + ": " + std::to_string(n) + " Chunks, Baum lückenlos");
    }
}

void test_textures(const std::string& game) {
    ChunkFile f = ChunkFile::load(path_join(game, "Cars/RX7/TEXTURES.BIN"));
    std::vector<TextureImage> tex = load_texture_packs(f);
    // Caliko06 car_assets.md: RX7/TEXTURES.BIN hat 112 Texturen.
    check(tex.size() == 112, "RX7-Texturen: " + std::to_string(tex.size()) + " (erwartet 112)");
    size_t bad_size = 0, bad_hash = 0;
    for (const TextureImage& t : tex) {
        if (t.pixels.size() != mip_chain_bytes(t.format, t.width, t.height, t.mip_count)) ++bad_size;
        // Namensfeld 0x18 Byte: längere Namen sind abgeschnitten, der Hash gilt für den vollen Namen.
        if (t.name.size() < 0x17 && string_hash(t.name) != t.hash) ++bad_hash;
    }
    check(bad_size == 0, "RX7-Texturen: Pixelgröße = Summe der Mip-Stufen (" + std::to_string(bad_size) + " falsch)");
    check(bad_hash == 0, "RX7-Texturen: Hash = string_hash(Name) bei ungekürzten Namen (" + std::to_string(bad_hash) + " falsch)");
}

void test_solids(const std::string& game) {
    ChunkFile f = ChunkFile::load(path_join(game, "Cars/RX7/GEOMETRY.BIN"));
    std::vector<Solid> solids = load_solids(f);
    // Caliko06 car_assets.md: RX7 hat 399 Solids.
    check(solids.size() == 399, "RX7-Solids: " + std::to_string(solids.size()) + " (erwartet 399)");
    size_t bad_hash = 0, bad_stride = 0, bad_tex = 0;
    for (const Solid& s : solids) {
        // Namensfeld 0x1c Byte: längere Namen sind abgeschnitten, der Hash gilt für den vollen Namen.
        if (s.name.size() < 0x1b && string_hash(s.name) != s.hash) ++bad_hash;
        if (s.vertex_stride != 36) ++bad_stride;
        for (const MeshGroup& g : s.groups)
            if (g.texture_slot >= s.texture_hashes.size()) ++bad_tex;
    }
    check(bad_hash == 0, "RX7-Solids: Hash = string_hash(Name) bei ungekürzten Namen (" + std::to_string(bad_hash) + " falsch)");
    check(bad_stride == 0, "RX7-Solids: Vertex 36 Byte (" + std::to_string(bad_stride) + " anders)");
    check(bad_tex == 0, "RX7-Solids: Texturslots gültig (" + std::to_string(bad_tex) + " falsch)");
}

}  // namespace

int main(int argc, char** argv) {
    const std::string game = argc > 1 ? argv[1] : ".local/game";
    try {
        test_hash();
        test_chunks(game);
        test_textures(game);
        test_solids(game);
    } catch (const std::exception& e) {
        check(false, std::string("Ausnahme: ") + e.what());
    }
    std::printf("%s (%d Fehler)\n", g_failures ? "FEHLGESCHLAGEN" : "BESTANDEN", g_failures);
    return g_failures ? 1 : 0;
}
