#include "scene/traffic_models.h"

#include <stdexcept>

#include "core/log.h"
#include "gfx/texture_cache.h"

namespace nfsu {

TrafficModels::Entry& TrafficModels::entry(const std::string& car, int paint) {
    const auto key = std::make_pair(car, paint);
    const auto it = models_.find(key);
    if (it != models_.end()) return it->second;
    Entry e;
    try {
        CarOptions options;
        options.traffic_skin = paint;
        const CarAssembly assembly = assemble_car(catalog_, car, options);
        e.model = std::make_unique<CarModel>(device_, textures_, assembly);
        e.solids.reserve(assembly.pieces.size());
        for (const CarPiece& piece : assembly.pieces) e.solids.push_back(assembly.solids[piece.solid].hash);
    } catch (const std::exception& error) {
        log_line("Verkehr: %s mit Lack %d nicht ladbar (%s)", car.c_str(), paint, error.what());
    }
    return models_.emplace(key, std::move(e)).first->second;
}

const CarModel* TrafficModels::model(const std::string& car, int paint) {
    return entry(car, paint).model.get();
}

std::vector<uint32_t> TrafficModels::solids(const std::string& car, int paint) {
    return entry(car, paint).solids;
}

bool TrafficModels::visible(Vec3 car, Vec3 eye, Vec3 forward) {
    const Vec3 d = car - eye;
    return dot(d, d) < kDrawDistance * kDrawDistance && dot(d, forward) > -kBehind;
}

void TrafficModels::draw(IDirect3DDevice9* device, const CarScene& scene,
                         const std::vector<TrafficInstance>& cars) const {
    for (const TrafficInstance& c : cars)
        if (c.model) c.model->draw(device, textures_, scene, c.pose);
}

}  // namespace nfsu
