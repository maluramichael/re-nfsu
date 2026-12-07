// Auto aus der Teile-Datenbank: GLOBALB-Leser (Teile, CarTypeInfo, Materialien), Marker, Zusammenbau aller Autos.
// Erwartungswerte: Caliko06 docs/re/car_assets.md, tuning.md, assets.md und die Spieldaten selbst.
// Bilder: NFSU_CAR_SHOTS=<ordner> setzen, dann rendert car_model_screenshots drei Autos als BMP (sonst übersprungen).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <string>
#include <vector>

#include "assets/car_parts.h"
#include "assets/car_presets.h"
#include "assets/chunk.h"
#include "assets/solid.h"
#include "assets/solid_markers.h"
#include "check.h"
#include "core/background.h"
#include "core/file.h"
#include "core/hash.h"
#include "gfx/com_ptr.h"
#include "gfx/device.h"
#include "gfx/model.h"
#include "gfx/texture_cache.h"
#include "platform/window.h"
#include "scene/car_model.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

ChunkFile load_globalb(const std::string& game) { return ChunkFile::load(path_join(game, "Global/GLOBALB.BUN")); }

std::string n(size_t v) { return std::to_string(v); }

const CarCatalog& catalog(const std::string& game) {
    static CarCatalog c(game);  // GLOBALB nur einmal je Testlauf laden
    return c;
}

}  // namespace

NFSU_TEST(car_hash_constants) {
    // Die als Zahlen geschriebenen Schlüssel entsprechen ihren Namen.
    check(car_attr::TextureName == string_hash("TEXTURE_NAME") && car_attr::InnerRadius == string_hash("INNER_RADIUS") &&
              car_attr::OuterRadius == string_hash("OUTER_RADIUS") && car_attr::Red == string_hash("RED") &&
              car_attr::Green == string_hash("GREEN") && car_attr::Blue == string_hash("BLUE"),
          "Attributschlüssel = string_hash(Name)");
    check(marker_hash::LeftHeadlight == string_hash("LEFT_HEADLIGHT") &&
              marker_hash::RightHeadlight == string_hash("RIGHT_HEADLIGHT") &&
              marker_hash::LeftBrakelight == string_hash("LEFT_BRAKELIGHT") &&
              marker_hash::RightBrakelight == string_hash("RIGHT_BRAKELIGHT") &&
              marker_hash::Exhaust == string_hash("EXHAUST") && marker_hash::LeftExhaust == string_hash("LEFT_EXHAUST") &&
              marker_hash::RightExhaust == string_hash("RIGHT_EXHAUST") &&
              marker_hash::CentreExhaust == string_hash("CENTRE_EXHAUST") &&
              marker_hash::ExhaustLeft == string_hash("EXHAUST_LEFT") &&
              marker_hash::ExhaustRight == string_hash("EXHAUST_RIGHT") &&
              marker_hash::RearLicensePlate == string_hash("REAR_LICENSE_PLATE") &&
              marker_hash::LicensePlateRear == string_hash("LICENSE_PLATE_REAR") &&
              marker_hash::Brake == string_hash("MARKER_BRAKE"),
          "Markerhashes = string_hash(Name)");
}

NFSU_TEST_DATA(car_part_database) {
    const CarPartDatabase db = CarPartDatabase::load(load_globalb(game_dir));
    // Caliko06 car_assets.md Abschnitt 2 / assets.md 0x34603: 4537 Teile, 8113 Attributpaare.
    check(db.parts().size() == 4537, "Teile-DB: " + n(db.parts().size()) + " Teile (erwartet 4537)");
    check(db.declared_attribute_count() == 8113, "Teile-DB: Kopf nennt " + n(db.declared_attribute_count()) +
                                                     " Attribute (erwartet 8113)");
    size_t used = 0;
    for (const CarPart& p : db.parts()) used += p.attributes.size();
    check(used <= 8113, "Teile-DB: " + n(used) + " Attribute benutzt, nicht mehr als deklariert");

    const CarPart* body = db.stock_part(string_hash("RX7"), CarSlot::Body);
    check(body && body->solid_for_lod(0) == string_hash("RX7_KIT00_BODY_A"), "RX7 Slot 5: Serienteil -> RX7_KIT00_BODY_A");
    const CarPart* wheel = db.stock_part(string_hash("RX7"), CarSlot::Wheel);
    check(wheel && wheel->solid_for_lod(0) == string_hash("RX7_KIT00_WHEEL_A"), "RX7 Slot 17: Serienrad RX7_KIT00_WHEEL_A");
    check(wheel && wheel->attribute_or(car_attr::InnerRadius, 0) == 17, "RX7-Serienrad: INNER_RADIUS 17 Zoll");

    // Lichtnamen: Hash von "_LEFT" mit dem TEXTURE_NAME-Wert als Startwert = Schlüssel im Solid (0x580b00).
    const CarPart* head = db.stock_part(string_hash("RX7"), CarSlot::Headlight);
    const uint32_t base = head ? head->attribute_or(car_attr::TextureName, 0) : 0;
    check(base == string_hash("RX7_KIT00_HEADLIGHT"), "RX7-Scheinwerfer: TEXTURE_NAME = Hash von RX7_KIT00_HEADLIGHT");
    check(string_hash("_LEFT", base) == 0x3679d0ba, "RX7-Scheinwerfer: Schlüssel _LEFT = 0x3679d0ba wie im Solid");

    const CarPart* paint = db.find_by_name(CarSlot::BasePaint, "GLOSS_L1_COLOR05");
    check(paint && paint->attribute_or(car_attr::Material, 0) == string_hash("REGPAINTRED") &&
              paint->attribute_or(car_attr::Red, 0) == 141,
          "Lack GLOSS_L1_COLOR05: Material REGPAINTRED, RED 141");

    // Caliko06 car_assets.md Abschnitt 1: alle 399 RX7-Solids sind von der Teile-DB referenziert.
    std::set<uint32_t> referenced;
    for (const CarPart& p : db.parts())
        for (uint32_t h : p.lod_solids) referenced.insert(h);
    size_t unreferenced = 0;
    for (const Solid& s : load_solids(ChunkFile::load(path_join(game_dir, "Cars/RX7/GEOMETRY.BIN"))))
        if (!referenced.count(s.hash)) ++unreferenced;
    check(unreferenced == 0, "RX7: alle Solids von der Teile-DB referenziert (" + n(unreferenced) + " nicht)");
}

NFSU_TEST_DATA(car_type_info) {
    const std::vector<CarTypeInfo> cars = load_car_types(load_globalb(game_dir));
    size_t tuners = 0, traffic = 0, bad_dir = 0, asym = 0, bad_wheel = 0;
    for (const CarTypeInfo& c : cars) {
        if (c.usage == 0) ++tuners;
        if (c.usage == 2) ++traffic;
        if (c.geometry_path != "CARS\\" + c.name + "\\GEOMETRY.BIN" ||
            !file_exists(path_join(game_dir, "Cars/" + c.name + "/GEOMETRY.BIN")))
            ++bad_dir;
        // Räder: vorn links/rechts und hinten rechts/links spiegelbildlich, Radius und Breite plausibel.
        const auto& w = c.wheels;
        if (std::fabs(w[0].hub.y + w[1].hub.y) > 1e-3f || std::fabs(w[2].hub.y + w[3].hub.y) > 1e-3f ||
            std::fabs(w[0].track + w[1].track) > 1e-3f || w[0].hub.x <= 0 || w[2].hub.x >= 0)
            ++asym;
        for (const CarWheel& x : w)
            if (x.radius < 0.2f || x.radius > 0.7f || x.width < 0.1f || x.width > 0.4f) ++bad_wheel;
    }
    // Caliko06 tuning.md Abschnitt 1: 35 Autos, 20 Tuner (+0xc54 = 0), 15 Verkehr (2).
    check(cars.size() == 35, "CarTypeInfo: " + n(cars.size()) + " Autos (erwartet 35)");
    check(tuners == 20 && traffic == 15, "CarTypeInfo: " + n(tuners) + " Tuner, " + n(traffic) + " Verkehr (20/15)");
    check(bad_dir == 0, "CarTypeInfo: Geometriepfad = Cars/<Name>/GEOMETRY.BIN vorhanden (" + n(bad_dir) + " falsch)");
    check(asym == 0, "CarTypeInfo: Räder links/rechts symmetrisch, vorn x>0, hinten x<0 (" + n(asym) + " falsch)");
    check(bad_wheel == 0, "CarTypeInfo: Radius 0.2..0.7, Breite 0.1..0.4 (" + n(bad_wheel) + " falsch)");
    for (const CarTypeInfo& c : cars) {
        if (c.name != "RX7") continue;
        // Daten RX7: Nabe vorn (1.24, 0.73, 0.12), Radius 0.3157 ~ Rad-Solid ±0.315.
        check(std::fabs(c.wheels[0].hub.x - 1.24f) < 1e-3f && std::fabs(c.wheels[0].radius - 0.3157f) < 1e-3f,
              "RX7: Nabe vorn x 1.24, Radius 0.3157");
        // Boden: Dachhöhe RX7_KIT00_ROOF_A 1.045 + Bodenabstand ~ Fahrzeughöhe 1.23 (CarPhysicsInfo +0x11c).
        check(std::fabs(c.ground_offset() - 0.196f) < 0.01f, "RX7: Ursprung 0.196 über dem Boden");
    }
}

NFSU_TEST_DATA(car_materials) {
    const std::vector<CarMaterial> mats = load_materials(load_globalb(game_dir));
    // Caliko06 car_assets.md Abschnitt 1: 139 Materialien in GLOBALB.
    check(mats.size() == 139, "Materialien: " + n(mats.size()) + " (erwartet 139)");
    size_t bad = 0;
    const CarMaterial* chrome = nullptr;
    const CarMaterial* plain = nullptr;
    for (const CarMaterial& m : mats) {
        if (m.name.size() < 0x1b && string_hash(m.name) != m.hash) ++bad;
        if (m.name == "CHROME") chrome = &m;
        if (m.name == "PLAINNOTHING") plain = &m;
    }
    check(bad == 0, "Materialien: Hash = string_hash(Name) (" + n(bad) + " falsch)");
    // car_assets.md Abschnitt 3: CHROME ohne Diffus, hohe Spiegelung; PLAINNOTHING ohne Diffusbereich.
    check(chrome && chrome->diffuse_min.x == 0 && chrome->envmap_min.x > 0.5f, "CHROME: Diffus 0, Spiegelung hoch");
    check(plain && plain->diffuse_range.x == 0 && plain->diffuse_range.y == 0, "PLAINNOTHING: Diffusbereich 0");
}

NFSU_TEST_DATA(car_solid_markers) {
    const auto markers = load_solid_markers(ChunkFile::load(path_join(game_dir, "Cars/RX7/GEOMETRY.BIN")));
    auto it = markers.find(string_hash("RX7_KIT00_HEADLIGHT_A"));
    bool left = false, right = false;
    if (it != markers.end())
        for (const SolidMarker& m : it->second) {
            if (m.hash == string_hash("LEFT_HEADLIGHT") && m.position().x > 1.7f && m.position().y > 0.5f) left = true;
            if (m.hash == string_hash("RIGHT_HEADLIGHT") && m.position().y < -0.5f) right = true;
        }
    check(left && right, "RX7_KIT00_HEADLIGHT_A: Marker LEFT_/RIGHT_HEADLIGHT vorn links/rechts");
    it = markers.find(string_hash("RX7_KIT00_REAR_BUMPER_A"));
    bool exhaust = false, plate = false;
    if (it != markers.end())
        for (const SolidMarker& m : it->second) {
            if (m.hash == string_hash("RIGHT_EXHAUST")) exhaust = true;
            if (m.hash == string_hash("REAR_LICENSE_PLATE")) plate = true;
        }
    check(exhaust && plate, "RX7_KIT00_REAR_BUMPER_A: Marker RIGHT_EXHAUST und REAR_LICENSE_PLATE");
}

NFSU_TEST_DATA(car_assemble_all) {
    const CarCatalog& cat = catalog(game_dir);
    size_t built = 0, no_wheels = 0, with_problems = 0, with_missing = 0, no_body = 0;
    std::string report;
    for (const CarTypeInfo& c : cat.cars()) {
        try {
            const CarAssembly a = assemble_car(cat, c.name);
            ++built;
            size_t wheels = 0;
            bool body = false;
            for (const CarPiece& p : a.pieces) {
                if (p.slot == CarSlot::Wheel) ++wheels;
                if (p.slot == CarSlot::Body) body = true;
                if (p.looks.size() != a.solids[p.solid].groups.size()) ++with_problems;
            }
            if (wheels != 4) ++no_wheels;
            if (!body) ++no_body;
            if (!a.problems.empty()) {
                ++with_problems;
                report += " " + c.name + ": " + a.problems.front() + ";";
            }
            if (!a.missing_textures.empty()) {
                ++with_missing;
                char buf[32];
                std::snprintf(buf, sizeof(buf), "%08x", a.missing_textures.front());
                report += " " + c.name + " fehlt Textur " + buf + " (" + n(a.missing_textures.size()) + ");";
            }
        } catch (const std::exception& e) {
            report += " " + c.name + ": " + e.what() + ";";
        }
    }
    check(built == cat.cars().size(), "Zusammenbau: " + n(built) + " von " + n(cat.cars().size()) + " Autos");
    check(no_body == 0, "Zusammenbau: jedes Auto hat eine Karosserie (Slot 5) (" + n(no_body) + " ohne)");
    check(no_wheels == 0, "Zusammenbau: jedes Auto hat 4 Räder (" + n(no_wheels) + " anders)");
    check(with_problems == 0, "Zusammenbau: alle Teile und Marker gefunden (" + n(with_problems) + " Autos mit Lücken)" + report);
    check(with_missing == 0, "Zusammenbau: alle Texturen nach Umleitung vorhanden (" + n(with_missing) + " Autos)");
}

NFSU_TEST_DATA(car_assemble_rx7) {
    const CarCatalog& cat = catalog(game_dir);
    const CarAssembly a = assemble_car(cat, "RX7");
    std::set<int> slots;
    size_t translucent = 0, painted = 0, exhausts = 0, plates = 0;
    float left_wheel_y = 0, right_wheel_y = 0;
    bool back_outside = false;
    for (const CarPiece& p : a.pieces) {
        slots.insert(static_cast<int>(p.slot));
        if (p.slot == CarSlot::Exhaust) ++exhausts;
        if (p.slot == CarSlot::LicensePlate) ++plates;
        if (p.slot == CarSlot::Wheel && p.wheel >= 0) {
            // Felgenseite des Rad-Solids (lokal y = 0) landet auf der Spur, die Rückwand (y = 0.184) innen.
            const Mat4 m = car_wheel_matrix(p, a.wheel_mounts[p.wheel], CarWheelPose());
            const float y = m.m[3][1];
            const float inner = 0.184f * m.m[1][1] + m.m[3][1];
            if (std::fabs(inner) >= std::fabs(y)) back_outside = true;
            if (y > left_wheel_y) left_wheel_y = y;
            if (y < right_wheel_y) right_wheel_y = y;
        }
        for (const SurfaceLook& l : p.looks) {
            if (l.translucent) ++translucent;
            if (l.texture == string_hash("RX7_SKIN1_GLOSS_L1_COLOR05")) ++painted;
        }
    }
    // Serienteile RX7 (Teile-DB): Grundteil, Stoßstangen, Spiegel, Karosserie, Dach, Haube, Kofferraum, Schweller,
    // Spoiler, Motor, Scheinwerfer, Rücklichter, Auspuff, Rad, Kennzeichen.
    for (int s : {0, 1, 2, 3, 4, 5, 7, 8, 9, 10, 11, 12, 13, 14, 15, 17, 18})
        check(slots.count(s) == 1, "RX7: Slot " + n(size_t(s)) + " belegt");
    check(exhausts >= 1, "RX7: Auspuff am Marker RIGHT_EXHAUST (" + n(exhausts) + ")");
    check(plates == 1, "RX7: Kennzeichen am Marker REAR_LICENSE_PLATE (" + n(plates) + ")");
    check(translucent > 0, "RX7: durchsichtige Gruppen (Fenster, Scheinwerferglas): " + n(translucent));
    check(painted > 0, "RX7: Gruppen mit Lackhaut RX7_SKIN1 -> RX7_SKIN1_GLOSS_L1_COLOR05: " + n(painted));
    // Radmitte = Spur 0.86 - Breite 0.225 / 2 = 0.7475, Außenkante = Spur ±0.86 (Render 0x56dc30, FUN_0056c250).
    check(!back_outside, "RX7: Rückwand der Räder liegt innen");
    check(std::fabs(left_wheel_y - 0.86f) < 1e-3f && std::fabs(right_wheel_y + 0.86f) < 1e-3f,
          "RX7: Radaußenkanten bei y = ±0.86 (" + std::to_string(left_wheel_y) + ", " + std::to_string(right_wheel_y) + ")");
    bool skin = false;
    for (const TextureImage& t : a.textures)
        if (t.hash == string_hash("RX7_SKIN1_GLOSS_L1_COLOR05") && t.width == 512 && t.pixels.size() == mip_chain_bytes(t.format, 512, 512, t.mip_count))
            skin = true;
    check(skin, "RX7: Lackhaut 512x512 mit allen Mip-Stufen erzeugt");
}

NFSU_TEST_DATA(car_two_paints) {
    // Zwei RX7 mit verschiedenem Lack: die Lackhaut-Gruppen zeigen auf verschiedene Texturen (eigener Hash je Lack).
    CarOptions red, blue;
    red.paint = "GLOSS_L1_COLOR05";
    blue.paint = "GLOSS_L1_COLOR03";
    const CarAssembly a = assemble_car(catalog(game_dir), "RX7", red);
    const CarAssembly b = assemble_car(catalog(game_dir), "RX7", blue);
    auto skin_of = [](const CarAssembly& x) {
        for (const CarPiece& p : x.pieces)
            if (p.slot == CarSlot::Body) return p.looks.front().texture;
        return 0u;
    };
    check(skin_of(a) != 0 && skin_of(a) != skin_of(b), "RX7 rot und blau: verschiedene Lackhaut-Texturen");
}

NFSU_TEST_DATA(car_assemble_rim) {
    // Felge aus Cars/WHEELS statt Serienrad: Teil "BBS CH 17" (Slot 17, Autohash WHEELS), Solid BBS_STYLE01_17_23_A.
    CarOptions opt;
    opt.rim = "BBS_STYLE01_17_23";
    const CarAssembly a = assemble_car(catalog(game_dir), "RX7", opt);
    size_t wheels = 0;
    for (const CarPiece& p : a.pieces)
        if (p.slot == CarSlot::Wheel && a.solids[p.solid].hash == string_hash("BBS_STYLE01_17_23_A")) ++wheels;
    check(wheels == 4, "RX7 mit BBS-Felge: 4 Räder aus Cars/WHEELS (" + n(wheels) + ")");
    check(a.problems.empty() && a.missing_textures.empty(), "RX7 mit BBS-Felge: alle Teile und Texturen gefunden");
}

// Karriere-Gegner tragen Aufkleberflächen mit den Platzhaltern DUMMY_DECAL1..8 (#3495). Das Spiel setzt dafür
// DEFAULTALPHA ein (0x56c3d0) und reiht die Gruppen nicht ein (0x40c910): nichts davon ist zu sehen, kein Weiß.
NFSU_TEST_DATA(car_preset_textures) {
    const CarCatalog& cat = catalog(game_dir);
    const std::vector<CarPreset> presets = load_car_presets(ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc")));
    std::set<uint32_t> expected = {0xd563656d, 0x21551b25};  // zwei Lichtschlüssel ohne Ersatz, in keinem Paket
    for (char c = '1'; c <= '8'; ++c) expected.insert(string_hash(std::string("DUMMY_DECAL") + c));
    size_t built = 0, unexpected = 0;
    for (const CarPreset& p : presets) {
        CarOptions o;
        o.parts = p.parts;
        try {
            const CarAssembly a = assemble_car(cat, p.car, o);
            ++built;
            for (const uint32_t h : a.missing_textures) unexpected += !expected.count(h);
        } catch (const std::exception&) {  // *_BASE mit Vinyl als Lack und eine leere Zeile
        }
    }
    check(built > 170 && unexpected == 0, n(built) + " Presets: nur Aufkleberplätze und zwei Lichtschlüssel ohne Textur, " +
                                              "unerwartet " + n(unexpected) + " (GLOBAL_SKIN1 wird zur Lackhaut)");

    // Gezeichnet sieht EDDIE_SKYLINE mit leeren Aufkleberplätzen aus wie ohne die Aufkleberteile (Slots 19..29).
    const auto eddie = std::find_if(presets.begin(), presets.end(),
                                    [](const CarPreset& p) { return p.key == "EDDIE_SKYLINE"; });
    check(eddie != presets.end(), "Preset EDDIE_SKYLINE da");
    if (eddie == presets.end()) return;
    CarOptions with, without;
    with.parts = eddie->parts;
    for (const auto& part : eddie->parts)
        if (part.first < 19 || part.first > 29) without.parts.push_back(part);
    check(without.parts.size() < with.parts.size(), "EDDIE_SKYLINE hat Aufkleberteile");

    set_background_mode();
    Window window("nfsu test car presets", 320, 240, false);
    Device device(window.handle(), window.width(), window.height());
    IDirect3DDevice9* d3d = device.get();
    TextureCache textures(d3d);
    cat.upload_textures(textures);
    auto render = [&](const CarOptions& o) {
        const CarModel car(d3d, textures, assemble_car(cat, eddie->car, o));
        std::vector<uint32_t> pixels;
        if (!device.begin_frame(0xff000000)) return pixels;
        setup_fixed_function(d3d);
        CarScene scene;
        scene.view = Mat4::look_at({3.2f, 4.1f, 1.8f}, {0, 0, 0.2f}, {0, 0, 1});
        scene.projection = Mat4::perspective(0.8f, 320.0f / 240.0f, 0.1f, 100.0f);
        scene.shadow = false;  // der Schatten richtet sich nach dem Hüllquader aller Teile
        car.draw(d3d, textures, scene, CarPose{});
        device.end_frame();
        ComPtr<IDirect3DSurface9> back, copy;
        D3DSURFACE_DESC desc;
        D3DLOCKED_RECT lr;
        if (FAILED(d3d->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, back.put())) || FAILED(back->GetDesc(&desc)) ||
            FAILED(d3d->CreateOffscreenPlainSurface(desc.Width, desc.Height, desc.Format, D3DPOOL_SYSTEMMEM, copy.put(),
                                                    nullptr)) ||
            FAILED(d3d->GetRenderTargetData(back.get(), copy.get())) ||
            FAILED(copy->LockRect(&lr, nullptr, D3DLOCK_READONLY)))
            return pixels;
        for (UINT y = 0; y < desc.Height; ++y) {
            const auto* row = reinterpret_cast<const uint32_t*>(static_cast<const uint8_t*>(lr.pBits) + size_t(y) * lr.Pitch);
            pixels.insert(pixels.end(), row, row + desc.Width);
        }
        copy->UnlockRect();
        return pixels;
    };
    const std::vector<uint32_t> a = render(with), b = render(without);
    size_t lit = 0, differing = 0;
    for (size_t i = 0; i < a.size() && i < b.size(); ++i) {
        lit += (b[i] & 0xffffff) != 0;
        differing += a[i] != b[i];
    }
    check(lit > 5000 && a.size() == b.size() && differing == 0,
          "Auto im Bild (" + n(lit) + " Pixel), leere Aufkleberplätze unsichtbar (" + n(differing) + " Pixel anders)");
}

// Rendert drei Autos in ein Fenster und speichert BMPs. Nur mit NFSU_CAR_SHOTS=<ordner>.
NFSU_TEST(car_model_screenshots) {
    const char* dir = std::getenv("NFSU_CAR_SHOTS");
    if (!dir) return;
    const CarCatalog& cat = catalog(game_dir);
    Window window("nfsu car_model", 1024, 768);
    Device device(window.handle(), window.width(), window.height());
    IDirect3DDevice9* d3d = device.get();
    TextureCache textures(d3d);
    cat.upload_textures(textures);

    struct Shot {
        const char* car;
        const char* paint;
        const char* rim;
        float yaw;
    };
    const Shot shots[] = {{"RX7", "GLOSS_L1_COLOR05", "", 0.7f},
                          {"SKYLINE", "GLOSS_L1_COLOR03", "", 2.6f},
                          {"GOLF", "GLOSS_L1_COLOR04", "BBS_STYLE01_17_23", -0.8f},
                          {"TAXI", "", "", 0.9f}};
    for (const Shot& s : shots) {
        CarOptions opt;
        if (*s.paint) opt.paint = s.paint;
        opt.rim = s.rim;
        const CarModel car(d3d, textures, assemble_car(cat, s.car, opt));
        for (int frame = 0; frame < 3; ++frame) {
            window.pump_messages();
            check(device.begin_frame(D3DCOLOR_XRGB(60, 66, 80)), std::string(s.car) + ": Bild begonnen");
            setup_fixed_function(d3d);
            const float dist = 5.2f;
            const Vec3 eye = {std::cos(s.yaw) * dist, std::sin(s.yaw) * dist, 1.3f};
            // Spielwelt ist rechtshändig (x vorn, y links, z oben: Marker LEFT_HEADLIGHT liegt bei +y),
            // Mat4::look_at bildet das seitenrichtig ab.
            const Mat4 view = Mat4::look_at(eye, {0, 0, 0.3f}, {0, 0, 1});
            const Mat4 proj = Mat4::perspective(0.8f, 1024.0f / 768.0f, 0.1f, 100.0f);
            d3d->SetTransform(D3DTS_VIEW, reinterpret_cast<const D3DMATRIX*>(&view));
            d3d->SetTransform(D3DTS_PROJECTION, reinterpret_cast<const D3DMATRIX*>(&proj));
            car.draw(d3d, textures, Mat4::identity());
            device.end_frame();
        }
        const std::string path = std::string(dir) + "/car_" + s.car + ".bmp";
        check(device.save_screenshot(path), std::string("Bild ") + path);
    }
}
