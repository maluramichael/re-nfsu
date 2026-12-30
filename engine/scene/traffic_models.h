#pragma once
// Zeichnet den Verkehr: je Auto und Lack ein CarModel (Haut <AUTO>_SKINn aus Cars/TEXTURES.BIN), alle Autos
// desselben Typs und Lacks teilen es. docs/module-traffic.md.
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "gfx/gfx_device.h"
#include "scene/car_model.h"

namespace nfsu {

class TextureCache;

struct TrafficInstance {
    const CarModel* model = nullptr;
    CarPose pose;
};

class TrafficModels {
public:
    // Eigene Werte: weiter weg bzw. weiter hinter der Kamera wird ein Auto nicht gezeichnet.
    static constexpr float kDrawDistance = 300.0f;
    static constexpr float kBehind = 15.0f;

    // Die Texturen von catalog müssen schon im Cache sein (CarCatalog::upload_textures).
    TrafficModels(GfxDevice* device, TextureCache& textures, const CarCatalog& catalog, int lod = 0)
        : device_(device), textures_(textures), catalog_(catalog), lod_(lod) {}

    // Baut das Modell beim ersten Aufruf. nullptr, wenn das Auto nicht ladbar ist (einmal im Log).
    const CarModel* model(const std::string& car, int paint);
    // Solid-Hashes des Modells (Lichtmarker für fx/race_effects).
    std::vector<uint32_t> solids(const std::string& car, int paint);
    size_t model_count() const { return models_.size(); }

    // Sichtbar sind Autos in Reichweite vor (und knapp neben) der Kamera.
    static bool visible(Vec3 car, Vec3 eye, Vec3 forward);
    void draw(GfxDevice* device, const CarScene& scene, const std::vector<TrafficInstance>& cars) const;

private:
    struct Entry {
        std::unique_ptr<CarModel> model;
        std::vector<uint32_t> solids;
    };
    Entry& entry(const std::string& car, int paint);

    GfxDevice* device_;
    TextureCache& textures_;
    const CarCatalog& catalog_;
    int lod_ = 0;
    std::map<std::pair<std::string, int>, Entry> models_;
};

}  // namespace nfsu
