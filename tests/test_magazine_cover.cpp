// Titelseiten der Magazine (docs/frontend/karriere-bildschirme.md, Abschnitt Magazine): Leser des Chunks 0x30230
// und die Zufallswahl wie im Original (0x51a8d0).
#include <algorithm>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

#include "assets/chunk.h"
#include "assets/magazine_cover_data.h"
#include "assets/texture_pack.h"
#include "check.h"
#include "core/file.h"
#include "core/xorshift.h"
#include "frontend/feng_package.h"
#include "game/career.h"
#include "game/magazine_cover.h"
#include "game/magazines.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

MagazineCoverData load(const std::string& game_dir) {
    return load_magazine_cover_data(ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN")));
}

bool inside(int index, size_t size) {
    return index >= 0 && size_t(index) < size;
}

// Jede Liste jeder Variante zeigt auf vorhandene Sätze (-1 kommt vor, das Original nimmt dann den ersten Satz,
// beim Modell heißt es kein Modellfoto), jeder Platz auf vorhandene Varianten.
bool references_resolve(const MagazineCoverData& d) {
    const size_t sizes[kCoverChoiceLists] = {d.mastheads.size(), d.headlines.size(), d.models.size(),
                                             d.backgrounds.size(), d.poses.size()};
    for (const CoverVariant& v : d.variants)
        for (int k = 0; k < kCoverChoiceLists; ++k) {
            if (v.count[size_t(k)] < 0 || v.count[size_t(k)] > kCoverListCapacity) return false;
            for (int i = 0; i < v.count[size_t(k)]; ++i) {
                const int32_t index = v.index[size_t(k)][size_t(i)];
                if (!inside(index, sizes[k]) && index != -1) return false;
            }
        }
    for (const CoverSlot& s : d.slots)
        for (const int32_t v : s.variants)
            if (!inside(v, d.variants.size())) return false;
    return true;
}

// Ruft f für jeden Eintrag der Liste k einer Variante auf, der auf einen Satz zeigt (-1 nicht).
template <typename F>
void each_listed(const CoverVariant& v, int k, F f) {
    for (int i = 0; i < v.count[size_t(k)]; ++i)
        if (v.index[size_t(k)][size_t(i)] >= 0) f(v.index[size_t(k)][size_t(i)]);
}

}  // namespace

NFSU_TEST_DATA(magazine_cover_tables) {
    const MagazineCoverData d = load(game_dir);
    check(d.names.size() == 26 && d.mastheads.size() == 30 && d.headlines.size() == 30 && d.models.size() == 41 &&
              d.backgrounds.size() == 54 && d.poses.size() == 44 && d.variants.size() == 30 && d.slots.size() == 27,
          "Anzahlen der acht Tabellen");
    check(references_resolve(d), "alle Verweise der Varianten und Plätze zeigen auf vorhandene Sätze");
    check(d.slots[0].name == d.names[0] && d.slots[0].name == 0x16e178f5, "Platz 0 trägt den Namen MAGAZINE_RACE_1");
    check(d.poses[0].values[0] == 94.0f && d.poses[0].values[10] == 1.0f, "Pose 0: erster und letzter Kamerawert");
    check(d.headlines[0].x == -150.0f && d.headlines[0].y == -119.0f && d.headlines[0].color == 0x69000000u,
          "Schlagzeile 0: Lage und Farbe");
}

// Die Wahl zieht je Liste mit Anzahl über 0 genau eine Zufallszahl, bei mehreren Varianten eine mehr davor.
NFSU_TEST_DATA(magazine_cover_choice) {
    const MagazineCoverData d = load(game_dir);
    bool valid = true, deterministic = true, draws_match = true;
    for (const CoverSlot& slot : d.slots) {
        for (uint32_t seed = 1; seed <= 64; ++seed) {
            uint32_t a = seed * 2654435761u, b = a, expected = a;
            const CoverRequest request{slot.name, 0};
            const auto first = choose_cover(d, request, a);
            const auto second = choose_cover(d, request, b);
            valid = valid && first && inside(first->variant, d.variants.size()) &&
                    inside(first->masthead, d.mastheads.size()) && inside(first->headline, d.headlines.size()) &&
                    (first->model == -1 || inside(first->model, d.models.size())) &&
                    inside(first->background, d.backgrounds.size()) && inside(first->pose, d.poses.size());
            deterministic = deterministic && first && second && first->variant == second->variant &&
                            first->pose == second->pose && a == b;
            if (!first) continue;
            if (slot.variants.size() > 1) xorshift_next(expected);
            for (int k = 0; k < kCoverChoiceLists; ++k)
                if (d.variants[size_t(first->variant)].count[size_t(k)] > 0) xorshift_next(expected);
            draws_match = draws_match && a == expected;
        }
    }
    check(valid, "jede Wahl liegt in den Tabellen (Modell -1: kein Modellfoto)");
    check(deterministic, "gleicher Zufallszustand, gleiche Titelseite");
    check(draws_match, "Zahl der Zufallsziehungen wie im Original");

    uint32_t rng = 7;
    check(!choose_cover(d, CoverRequest{0x12345678u, 0}, rng) && rng == 7, "unbekannter Platz zieht nichts");
    for (const CoverSlot& slot : d.slots) {
        if (slot.variants.size() < 2) continue;
        rng = 7;
        const auto forced = choose_cover(d, CoverRequest{slot.name, 1}, rng);
        check(forced && forced->variant == slot.variants[1], "erzwungene Variante 1");
        break;
    }
}

// Jede Textur, die ein Platz über seine Varianten erreichen kann, liegt in MAGAZINE_TEXTURES.BIN.
NFSU_TEST_DATA(magazine_cover_textures) {
    const MagazineCoverData d = load(game_dir);
    std::set<uint32_t> have;
    for (const TextureImage& t :
         load_texture_packs(ChunkFile::load(path_join(game_dir, "FrontEnd/MAGAZINE_TEXTURES.BIN")))) {
        have.insert(t.hash);
    }
    std::string list;
    const auto absent = [&](uint32_t texture) {
        if (have.count(texture)) return;
        char hex[16];
        std::snprintf(hex, sizeof hex, " %08x", texture);
        list += hex;
    };
    for (const CoverSlot& s : d.slots)
        for (const int32_t vi : s.variants) {
            const CoverVariant& v = d.variants[size_t(vi)];
            each_listed(v, 0, [&](int32_t at) { absent(d.mastheads[size_t(at)].texture); });
            each_listed(v, 2, [&](int32_t at) { absent(d.models[size_t(at)].texture); });
            each_listed(v, 3, [&](int32_t at) { absent(d.backgrounds[size_t(at)].texture); });
        }
    check(list.empty(), "fehlende Texturen:" + list);
}

// Underground has magazine covers only, DVD covers came with Underground 2 (docs/frontend/karriere-bildschirme.md).
// Nothing in the game data names one: no package, no texture, and the only labels with "DVD" are the messages
// about the disc drive of the GameCube.
NFSU_TEST_DATA(career_no_dvd_covers) {
    const auto count = [](const std::vector<std::string>& names, const char* word) {
        return std::count_if(names.begin(), names.end(),
                             [&](const std::string& n) { return n.find(word) != std::string::npos; });
    };
    std::vector<std::string> names;
    for (const char* rel : {"FrontEnd/FrontB.lzc", "Global/GLOBALB.BUN", "Global/InGameB.lzc"})
        for (const frontend::FengPackage& p : frontend::load_feng_packages(ChunkFile::load(path_join(game_dir, rel))))
            names.push_back(p.name);
    check(count(names, "Magazine") > 0, "the search finds the magazine packages");
    for (const char* rel : {"FrontEnd/FrontB.lzc", "FrontEnd/MAGAZINE_TEXTURES.BIN", "Global/GLOBALB.BUN"})
        for (const TextureImage& t : load_texture_packs(ChunkFile::load(path_join(game_dir, rel))))
            names.push_back(t.name);
    check(count(names, "MAG_ICONS_") > 0, "the search finds the magazine pictures");
    check(count(names, "DVD") + count(names, "Dvd") + count(names, "dvd") == 0, "no package or texture for a DVD");

    const std::vector<uint8_t> raw = read_file(path_join(game_dir, "Languages/Labels.bin"));
    const std::string labels(raw.begin(), raw.end());
    check(labels.find("MAGAZINE") != std::string::npos, "the label file is readable text");
    int dvd = 0, drive = 0;
    for (size_t at = labels.find("DVD"); at != std::string::npos; at = labels.find("DVD", at + 1)) {
        ++dvd;
        if (at >= 4 && labels.compare(at - 4, 14, "GCN_DVD_STATE_") == 0) ++drive;
    }
    check(dvd == 5 && drive == dvd,
          "labels with DVD: " + std::to_string(dvd) + ", about the drive: " + std::to_string(drive));

    // Kinds: 0 part level, 1 magazine, 2 car, 3 track. Kind 4 (two events) carries no value. WinEvent 0x5a0dc0 only
    // acts on kind 1.
    bool known = true;
    int covers = 0;
    for (const CareerEvent& e : load_career_events(ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"))))
        for (const CareerReward& r : e.rewards) {
            known = known && (r.kind <= 3 || (r.kind == 4 && r.value == 0 && r.arg == 0));
            if (r.kind == 1 && magazine_slot(r.value) >= 0) ++covers;
        }
    check(known, "no event reward of an unknown kind");
    check(covers == 11, "events reward 11 covers, all of them magazines");
}
