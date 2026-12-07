// Karrieregegner aus dem Event (assets/car_presets.h, game/career_race.h): Preset-Hash auf Auto, Können je
// Schwierigkeit, Anbauteile.
#include <algorithm>
#include <cstring>
#include <set>
#include <string>
#include <vector>

#include "assets/car_presets.h"
#include "assets/chunk.h"
#include "check.h"
#include "core/file.h"
#include "core/hash.h"
#include "game/career_race.h"
#include "physics/car_info.h"
#include "scene/car_model.h"

using namespace nfsu;
using nfsu::test::check;

// Auch die Presets, die keine Gegnerzeile nennt: <AUTO>_BASE trägt als Lack eine Vinylfarbe ohne Materialattribut
// und bekommt dann das Vorgabematerial (#3499). Nur die eine leere Zeile ohne Auto bleibt aus.
NFSU_TEST_DATA(career_all_presets_assemble) {
    const std::vector<CarPreset> presets =
        load_car_presets(ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc")));
    const CarCatalog catalog(game_dir);
    size_t built = 0, empty = 0;
    for (const CarPreset& p : presets) {
        if (p.car.empty()) {
            ++empty;
            continue;
        }
        CarOptions o;
        o.parts = p.parts;
        try {
            assemble_car(catalog, p.car, o);
            ++built;
        } catch (const std::exception& ex) {
            check(false, "Preset " + p.key + " (" + p.car + "): " + ex.what());
        }
    }
    check(built == 183 && empty == 1,
          "alle Preset-Autos bauen: " + std::to_string(built) + ", leer " + std::to_string(empty));
}

// Zwölf Presets nennen als Lack einen Hash, den kein Teil hat (#3505). Im Spiel bleibt Slot 30 dann leer: keine
// zusammengesetzte Haut, die Karosserie zeigt die Puffertextur DUMMY_SKIN<n> mit dem Material DEFAULT. Kein
// Karrieregegner und kein vorgegebenes Spielerauto nutzt eines davon.
NFSU_TEST_DATA(career_presets_without_paint) {
    const ChunkFile frontb = ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"));
    const std::vector<CarPreset> presets = load_car_presets(frontb);
    const CarCatalog catalog(game_dir);

    std::set<uint32_t> paints;
    for (const CarPart& p : catalog.parts().parts())
        if (p.slot == static_cast<uint8_t>(CarSlot::BasePaint)) paints.insert(p.part_hash);

    uint32_t dummy = string_hash("DUMMY_SKIN1");  // nicht const: v141 warnt sonst beim Rechnen zur Übersetzungszeit
    check(catalog.material(string_hash("DEFAULT")) != nullptr, "Material DEFAULT vorhanden");
    const CarMaterialConstants fallback = car_material_constants(catalog.material(string_hash("DEFAULT")));
    std::set<uint32_t> unpainted;
    for (const CarPreset& p : presets) {
        const bool known = std::none_of(p.parts.begin(), p.parts.end(), [&](const std::pair<uint8_t, uint32_t>& c) {
            return c.first == static_cast<uint8_t>(CarSlot::BasePaint) && !paints.count(c.second);
        });
        if (p.car.empty() || known) continue;
        unpainted.insert(p.hash);

        CarOptions o;
        o.parts = p.parts;
        const CarAssembly a = assemble_car(catalog, p.car, o);
        size_t dummy_groups = 0, wrong = 0, paint_groups = 0;
        for (const CarPiece& piece : a.pieces) {
            const Solid& solid = a.solids[piece.solid];
            for (size_t g = 0; g < solid.groups.size() && g < piece.looks.size(); ++g) {
                const SurfaceLook& look = piece.looks[g];
                if (look.texture == dummy) {
                    ++dummy_groups;
                    wrong += look.translucent;
                }
                wrong += look.texture == string_hash(a.car + "_SKIN1") || look.texture == string_hash("GLOBAL_SKIN1");
                const uint8_t m = solid.groups[g].material_slot;
                if (m < solid.material_hashes.size() && solid.material_hashes[m] == string_hash("CARSKIN")) {
                    ++paint_groups;
                    // NOLINTNEXTLINE(bugprone-suspicious-memory-comparison): nur float, Bytevergleich gewollt
                    wrong += std::memcmp(&look.material, &fallback, sizeof(fallback)) != 0;
                }
            }
        }
        const bool composed = std::any_of(a.textures.begin(), a.textures.end(), [&](const TextureImage& t) {
            return t.name.rfind(a.car + "_SKIN1_", 0) == 0;
        });
        check(!composed && dummy_groups > 0 && paint_groups > 0 && wrong == 0,
              p.key + ": DUMMY_SKIN1 in " + std::to_string(dummy_groups) + " Gruppen, Material DEFAULT in " +
                  std::to_string(paint_groups) + ", falsch " + std::to_string(wrong));
    }
    check(unpainted.size() == 12, "Presets ohne Lackteil: " + std::to_string(unpainted.size()));

    size_t used = 0;
    for (const CareerEvent& e : load_career_events(frontb)) {
        used += unpainted.count(e.forced_car);
        for (const CareerOpponent& op : e.opponents) used += unpainted.count(op.preset_hash);
    }
    check(used == 0, "kein Karrieregegner ohne Lack: " + std::to_string(used));
}

NFSU_TEST_DATA(career_opponent_presets) {
    const ChunkFile frontb = ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"));
    const std::vector<CareerEvent> events = load_career_events(frontb);
    const std::vector<CarPreset> presets = load_car_presets(frontb);
    check(presets.size() == 184, "184 Preset-Autos in 0x30220: " + std::to_string(presets.size()));

    std::set<uint32_t> used;
    int rows = 0, missing = 0;
    for (const CareerEvent& e : events)
        for (const CareerOpponent& op : e.opponents) {
            ++rows;
            if (find_car_preset(presets, op.preset_hash))
                used.insert(op.preset_hash);
            else
                ++missing;
        }
    check(rows == 313 && missing == 0, "313 Gegnerzeilen, jeder Preset-Hash gefunden (" + std::to_string(rows) +
                                           ", fehlen " + std::to_string(missing) + ")");

    // Jedes verwendete Preset muss fahrbar (Physik) und zeichenbar (Geometrie, Teile) sein.
    const std::vector<CarInfo> infos = load_car_infos(ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN")));
    const CarCatalog catalog(game_dir);
    std::set<std::string> models;
    int broken = 0, with_kit = 0;
    for (uint32_t hash : used) {
        const CarPreset& p = *find_car_preset(presets, hash);
        models.insert(p.car);
        try {
            find_car_info(infos, p.car);
            CarOptions o;
            o.parts = p.parts;
            const CarAssembly a = assemble_car(catalog, p.car, o);
            const CarAssembly stock = assemble_car(catalog, p.car);
            bool differs = a.pieces.size() != stock.pieces.size();
            for (size_t i = 0; !differs && i < a.pieces.size(); ++i)
                differs = a.solids[a.pieces[i].solid].hash != stock.solids[stock.pieces[i].solid].hash;
            with_kit += differs;
        } catch (const std::exception& ex) {
            ++broken;
            check(false, "Preset " + p.key + " (" + p.car + "): " + ex.what());
        }
    }
    check(broken == 0 && models.size() == 20,
          std::to_string(used.size()) + " Presets, " + std::to_string(models.size()) + " Automodelle, alle ladbar");
    check(with_kit > int(used.size()) / 2, "Presets bringen Anbauteile mit: " + std::to_string(with_kit));

    // Event 1 "Jose's Got Your Back": Autos und Können aus den Gegnerzeilen, nicht zufällig.
    const CareerEvent* e = find_career_event(events, 1);
    check(e && !e->opponents.empty(), "Event 1 hat Gegner");
    if (!e) return;
    for (int d = 0; d < 3; ++d) {
        const CareerRun run(*e, d, career_entrants(*e, "MIATA", presets));
        const RaceSetup s = career_race_setup(run, {});
        bool same = s.opponent_cars.size() == e->opponents.size() && s.opponent_skills.size() == e->opponents.size();
        for (size_t k = 0; same && k < e->opponents.size(); ++k)
            same = s.opponent_cars[k] == find_car_preset(presets, e->opponents[k].preset_hash)->car &&
                   run.entrants()[k + 1].name == e->opponents[k].name &&
                   s.opponent_skills[k] == e->opponents[k].skill[d];
        check(same && s.rubber_strength == e->rubber_band && s.drift_factor == e->ai_factor[d],
              "Schwierigkeit " + std::to_string(d) + ": Autos, Namen, Können und Gummiband aus dem Event");
    }
}
