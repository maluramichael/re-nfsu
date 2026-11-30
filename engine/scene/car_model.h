#pragma once
#include <d3d9.h>

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "assets/car_parts.h"
#include "assets/texture_flags.h"
#include "assets/solid.h"
#include "assets/texture_pack.h"
#include "core/math.h"
#include "gfx/surface_look.h"

namespace nfsu {

class CarMesh;
class TextureCache;

// Gemeinsame Daten aller Autos: Teile-Datenbank, CarTypeInfo und Materialien aus Global/GLOBALB.BUN,
// dazu die geteilten Texturen aus GLOBALB (Fenster, Fahrer, CARBOTTOM, Gitter) und Cars/TEXTURES.BIN
// (Häute der Verkehrsautos, Logos). Einmal laden, für alle Autos benutzen.
class CarCatalog {
public:
    explicit CarCatalog(const std::string& data_dir);

    const std::string& data_dir() const { return data_dir_; }
    const CarPartDatabase& parts() const { return parts_; }
    const std::vector<CarTypeInfo>& cars() const { return cars_; }
    const CarTypeInfo& car(const std::string& name) const;  // wirft bei unbekanntem Namen
    const CarMaterial* material(uint32_t hash) const;        // nullptr, wenn unbekannt
    const std::vector<CarMaterial>& materials() const { return materials_; }

    // Lädt die geteilten Texturen in den Cache. Einmal je TextureCache aufrufen, vor dem ersten CarModel.
    void upload_textures(TextureCache& textures) const;
    bool has_texture(uint32_t hash) const { return alpha_.count(hash) != 0; }
    // Alpha-Angaben einer geteilten Textur (TPK-Record +0x55/+0x56); leer, wenn unbekannt.
    TextureAlpha texture_alpha(uint32_t hash) const;

private:
    std::string data_dir_;
    CarPartDatabase parts_;
    std::vector<CarTypeInfo> cars_;
    std::vector<CarMaterial> materials_;
    std::unordered_map<uint32_t, size_t> material_index_;
    std::vector<TextureImage> textures_;
    std::unordered_map<uint32_t, TextureAlpha> alpha_;
};

struct CarOptions {
    int lod = 0;                              // Detailstufe 0 = A .. 3 = D
    std::string paint = "GLOSS_L1_COLOR05";   // Name eines Lackteils (Slot 30) im Stringpool der Teile-Datenbank
    std::string rim;                          // Felge aus Cars/WHEELS über ihr Solid ohne LOD-Buchstaben, z. B.
                                              // "BBS_STYLE01_17_23" (Teil "BBS CH 17"); leer = Serienrad
    bool brake_lights = false;                // Bremslichter an (FUN_0056cae0: beim Bremsen _ON statt _OFF)
    int traffic_skin = 1;                     // Verkehrsautos: <AUTO>_SKIN1..8 aus Cars/TEXTURES.BIN
};

// Ein platziertes Solid: Matrix Teil -> Auto (Zeilenvektor wie D3D) und je Mesh-Gruppe das Aussehen.
struct CarPiece {
    size_t solid = 0;  // Index in CarAssembly::solids
    CarSlot slot = CarSlot::Base;
    Mat4 local = Mat4::identity();
    std::vector<SurfaceLook> looks;
};

// Ein fertig zusammengesetztes Auto, nur CPU-Daten (ohne Gerät testbar).
struct CarAssembly {
    std::string car;
    bool traffic = false;
    float ground_offset = 0;   // Fahrzeugursprung liegt so weit über dem Boden (Radius minus Nabenhöhe)
    std::vector<Solid> solids;
    std::vector<CarPiece> pieces;
    std::vector<TextureImage> textures;        // eigenes Paket, erzeugte Lackhaut, Felgen- und Kennzeichenpakete
    std::vector<uint32_t> missing_textures;    // nach der Umleitung in keinem geladenen Paket
    std::vector<std::string> problems;         // fehlende Teileordner oder Marker, lesbar
    // Teile, deren Solid-Hashes in keiner Datei stehen (z. B. Serienspoiler vieler Autos). Das Spiel zeichnet dort
    // ebenfalls nichts: CarRenderInfo 0x56a130 bekommt von Solid_FindInAllLists 0x540680 dann 0.
    std::vector<std::string> absent_parts;
};

// Baut ein Serienauto aus der Teile-Datenbank. Wirft bei unbekanntem Auto oder Lack-/Felgennamen.
CarAssembly assemble_car(const CarCatalog& catalog, const std::string& car, const CarOptions& options = CarOptions());

// Ein Auto auf der GPU.
class CarModel {
public:
    // Lädt die Texturen der Assembly in den Cache (die geteilten über CarCatalog::upload_textures).
    CarModel(IDirect3DDevice9* device, TextureCache& textures, const CarAssembly& assembly);
    ~CarModel();
    CarModel(const CarModel&) = delete;
    CarModel& operator=(const CarModel&) = delete;

    // Zeichnet erst alle undurchsichtigen, dann alle durchsichtigen Gruppen. Setzt die Zustände danach zurück.
    void draw(IDirect3DDevice9* device, const TextureCache& textures, const Mat4& world) const;

    const std::string& car() const { return car_; }
    float ground_offset() const { return ground_offset_; }

private:
    struct Piece {
        const CarMesh* mesh;
        Mat4 local;
        std::vector<SurfaceLook> looks;
    };
    std::string car_;
    float ground_offset_ = 0;
    std::vector<std::unique_ptr<CarMesh>> meshes_;
    std::vector<Piece> pieces_;
};

}  // namespace nfsu
