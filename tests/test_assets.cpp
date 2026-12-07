// Asset-Leser gegen echte Spieldateien (Cars/RX7, Tracks/TRACKB1001.lzc) und die Zahlen aus Caliko06.
#include <string>

#include "assets/chunk.h"
#include "assets/jdlz.h"
#include "assets/solid.h"
#include "assets/texture_pack.h"
#include "check.h"
#include "core/file.h"
#include "core/hash.h"

using namespace nfsu;
using nfsu::test::check;

NFSU_TEST(hash_string) {
    // Aufeinanderfolgende LOD-Buchstaben ergeben aufeinanderfolgende Hashes (Caliko06 car_assets.md).
    check(string_hash("RX7_STYLE19_SPOILER_A") + 1 == string_hash("RX7_STYLE19_SPOILER_B"), "Hash: LOD A/B benachbart");
    check(string_hash("") == 0xFFFFFFFFu, "Hash: leer = Startwert");
    check(string_hash("a") == 0x40u, "Hash: ein Zeichen ((-1) * 33 + 97 = 64)");
}

NFSU_TEST(jdlz_stream) {
    // Handgebauter Strom: Steuerbyte kind 0x1C (Literal, Literal, 3 Rückverweise, Literal), form 0x03 (nah, nah,
    // fern). Nah Abstand 2 Länge 6 (überlappt), nah Abstand 8 Länge 12, fern Abstand 17 Länge 3.
    const uint8_t packed[] = {'J', 'D', 'L',  'Z',  0x02, 0x10, 0,    0,    24,   0,    0,    0,    27, 0,
                              0,   0,   0x1C, 0x03, 'a',  'b',  0x01, 0x03, 0x07, 0x09, 0x00, 0x00, 'Z'};
    const std::vector<uint8_t> out = jdlz_decompress(ByteView{packed, sizeof(packed)});
    check(std::string(out.begin(), out.end()) == "ababababababababababbabZ", "JDLZ: Literale, nahe und ferne Form");
    bool threw = false;
    try {
        jdlz_decompress(ByteView{packed, sizeof(packed) - 1});
    } catch (const std::exception&) {
        threw = true;
    }
    check(threw, "JDLZ: abgeschnittener Strom wirft");
}

static size_t count_chunks(const ChunkFile& f) {
    size_t n = 0;
    f.walk([&](const Chunk&, int) { ++n; });  // wirft, wenn Kinder ihren Container nicht genau füllen
    return n;
}

NFSU_TEST_DATA(chunks_tile_exactly) {
    const std::string& game = game_dir;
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

NFSU_TEST_DATA(texture_pack_rx7) {
    const std::string& game = game_dir;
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
    check(bad_hash == 0,
          "RX7-Texturen: Hash = string_hash(Name) bei ungekürzten Namen (" + std::to_string(bad_hash) + " falsch)");
}

NFSU_TEST_DATA(solids_rx7) {
    const std::string& game = game_dir;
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
    check(bad_hash == 0,
          "RX7-Solids: Hash = string_hash(Name) bei ungekürzten Namen (" + std::to_string(bad_hash) + " falsch)");
    check(bad_stride == 0, "RX7-Solids: Vertex 36 Byte (" + std::to_string(bad_stride) + " anders)");
    check(bad_tex == 0, "RX7-Solids: Texturslots gültig (" + std::to_string(bad_tex) + " falsch)");
}
