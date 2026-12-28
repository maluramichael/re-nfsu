// Brake discs, the door line of body kits and the hood and spoiler layer of the paint (docs/module-car_visual.md).
#include <cmath>
#include <string>
#include <vector>

#include "assets/chunk.h"
#include "assets/texture_pack.h"
#include "check.h"
#include "core/file.h"
#include "core/hash.h"
#include "scene/car_brakes.h"
#include "scene/car_model.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

std::vector<const CarPiece*> pieces_of(const CarAssembly& a, CarSlot slot) {
    std::vector<const CarPiece*> out;
    for (const CarPiece& p : a.pieces)
        if (p.slot == slot) out.push_back(&p);
    return out;
}

// (Slot, part hash) of the part with this car, slot and level.
std::pair<uint8_t, uint32_t> choice(const CarCatalog& catalog, const std::string& car, CarSlot slot, int level) {
    for (const CarPart* p : catalog.parts().parts_for(string_hash(car), slot))
        if (p->level == level) return {static_cast<uint8_t>(slot), p->part_hash};
    throw std::runtime_error(car + ": no part of level " + std::to_string(level));
}

uint32_t body_texture(const CarAssembly& a) {
    for (const CarPiece* p : pieces_of(a, CarSlot::Body))
        if (!p->looks.empty()) return p->looks.front().texture;
    return 0;
}

uint32_t roof_texture(const CarAssembly& a) {
    for (const CarPiece* p : pieces_of(a, CarSlot::Roof))
        if (!p->looks.empty()) return p->looks.front().texture;
    return 0;
}

const TextureImage* texture_of(const CarAssembly& a, uint32_t hash) {
    for (const TextureImage& t : a.textures)
        if (t.hash == hash) return &t;
    return nullptr;
}

}  // namespace

NFSU_TEST(car_brake_mount) {
    SolidMarker marker;
    marker.hash = string_hash("MARKER_BRAKE");
    marker.matrix = Mat4::identity();
    marker.matrix.m[3][1] = 0.1f;
    // Right wheel (track below 0): the disc is the marker's depth, scaled with the width, inside the rim face.
    const BrakeMount right = brake_mount(-0.86f, 2 * kWheelModelWidth, {marker});
    check(std::fabs(right.lateral - (-0.66f)) < 1e-5f, "right: " + std::to_string(right.lateral));
    check(right.local.m[1][1] == 1.0f, "right: not mirrored");
    const BrakeMount left = brake_mount(0.86f, 2 * kWheelModelWidth, {marker});
    check(std::fabs(left.lateral - 0.66f) < 1e-5f && left.local.m[1][1] == -1.0f, "left: mirrored");
    const BrakeMount bare = brake_mount(-0.86f, 0.2f, {});
    check(std::fabs(bare.lateral - (-0.76f)) < 1e-5f, "no marker: middle of the wheel");
}

NFSU_TEST_DATA(car_brake_discs) {
    const CarCatalog catalog(path_join(game_dir, ""));
    CarOptions upgraded;
    upgraded.brake_level = 3;
    const CarAssembly stock = assemble_car(catalog, "RX7");
    const CarAssembly three = assemble_car(catalog, "RX7", upgraded);
    const std::vector<const CarPiece*> discs = pieces_of(stock, CarSlot::Brake);
    check(discs.size() == 4 && pieces_of(three, CarSlot::Brake).size() == 4, "one disc per wheel");
    check(stock.solids[discs.front()->solid].hash != three.solids[pieces_of(three, CarSlot::Brake).front()->solid].hash,
          "level 3 has its own disc");
    check(stock.problems.empty() && three.problems.empty() && three.missing_textures.empty(), "all found");

    CarWheelPose turned;
    turned.spin = 1.3f;
    for (const CarPiece* disc : discs) {
        const CarWheelMount& mount = stock.wheel_mounts[disc->wheel];
        const Mat4 still = car_wheel_matrix(*disc, mount, CarWheelPose());
        const Mat4 spun = car_wheel_matrix(*disc, mount, turned);
        bool same = true;
        for (int r = 0; r < 4; ++r)
            for (int c = 0; c < 4; ++c) same = same && still.m[r][c] == spun.m[r][c];
        check(same, "the disc does not turn with the wheel");
        // Inside the wheel: between the rim face (track) and its back.
        check(std::fabs(still.m[3][1]) < 0.86f && std::fabs(still.m[3][1]) > 0.86f - 0.225f,
              "disc inside the wheel, y " + std::to_string(still.m[3][1]));
    }

    CarOptions far_away;
    far_away.lod = 2;
    check(pieces_of(assemble_car(catalog, "RX7", far_away), CarSlot::Brake).empty(), "no discs from LOD C on");

    // A preset part wins over the level (opponents).
    CarOptions preset;
    preset.parts = {{static_cast<uint8_t>(CarSlot::Brake), choice(catalog, "BRAKES", CarSlot::Brake, 3).second}};
    const CarAssembly from_preset = assemble_car(catalog, "RX7", preset);
    check(from_preset.solids[pieces_of(from_preset, CarSlot::Brake).front()->solid].hash ==
              three.solids[pieces_of(three, CarSlot::Brake).front()->solid].hash,
          "the preset part is drawn");

    // The brake colour of slot 39 changes the calliper of an upgraded disc, not of the stock one.
    uint32_t paint = 0;
    for (const CarPart& p : catalog.parts().parts())
        if (p.slot == static_cast<uint8_t>(CarSlot::BasePaint) && p.name == "GLOSS_L1_COLOR03") paint = p.part_hash;
    auto calliper = [&](int level, uint32_t colour) {
        CarOptions o;
        o.brake_level = level;
        if (colour) o.parts = {{static_cast<uint8_t>(CarSlot::PaintBrake), colour}};
        const CarAssembly a = assemble_car(catalog, "RX7", o);
        std::vector<float> diffuse;
        for (const SurfaceLook& l : pieces_of(a, CarSlot::Brake).front()->looks)
            diffuse.insert(diffuse.end(), l.material.diffuse_min, l.material.diffuse_min + 3);
        return diffuse;
    };
    check(calliper(3, paint) != calliper(3, 0), "level 3: the calliper takes the colour");
    check(calliper(0, paint) == calliper(0, 0), "stock: it does not");
}

NFSU_TEST_DATA(car_door_line_of_body_kits) {
    const CarCatalog catalog(path_join(game_dir, ""));
    const CarAssembly stock = assemble_car(catalog, "RX7");
    CarOptions bumper;
    bumper.parts = {choice(catalog, "RX7", CarSlot::FrontBumper, 1)};
    const CarAssembly kit = assemble_car(catalog, "RX7", bumper);
    check(body_texture(kit) == string_hash(std::string("RX7_SKIN1_") + kDefaultCarPaint + "_KIT"),
          "a bumper above stock takes the skin of body kits");
    check(body_texture(stock) == string_hash(std::string("RX7_SKIN1_") + kDefaultCarPaint), "stock keeps its skin");
    const TextureImage* a = texture_of(stock, body_texture(stock));
    const TextureImage* b = texture_of(kit, body_texture(kit));
    check(a && b && a->pixels != b->pixels, "the door lines differ");

    // Only front bumper, rear bumper and body count.
    CarOptions roof;
    roof.parts = {choice(catalog, "RX7", CarSlot::Roof, 2)};
    const CarAssembly with_roof = assemble_car(catalog, "RX7", roof);
    check(roof_texture(with_roof) == string_hash(std::string("RX7_SKIN1_") + kDefaultCarPaint),
          "a roof scoop does not");
}

// CompositeSkin layer 0 (GetHoodSpoilerHash 0x5a9930) has nothing to draw with the PC data: no part for slots 35 and
// 36, no car with one of its textures. Should this fail, the layer has to be built (scene/car_paint_skin.h).
NFSU_TEST_DATA(car_hood_spoiler_layer_has_no_data) {
    const CarCatalog catalog(path_join(game_dir, ""));
    for (const CarPart& p : catalog.parts().parts()) check(p.slot != 35 && p.slot != 36, p.name + ": slot 35 or 36");

    std::vector<uint32_t> names;
    for (const CarTypeInfo& car : catalog.cars())
        for (const char* suffix : {"_HOOD", "_SPOILER", "_HOOD_SPOILER"})
            names.push_back(string_hash(car.name + suffix));
    for (uint32_t hash : names) check(!catalog.has_texture(hash), "shared texture for hood or spoiler");
    size_t packs = 0;
    for (const CarTypeInfo& car : catalog.cars())
        for (const char* file : {"TEXTURES.BIN", "VINYLS.BIN"}) {
            const std::string path = path_join(path_join(path_join(game_dir, "Cars"), car.name), file);
            if (!file_exists(path)) continue;
            ++packs;
            check(load_texture_packs(ChunkFile::load(path), &names).empty(), car.name + "/" + file);
        }
    check(packs > 20, "packs looked at: " + std::to_string(packs));
}
