#pragma once
#include <d3d9.h>

#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "core/math.h"
#include "gfx/model.h"

namespace nfsu {

class TextureCache;

// Die Stadt aus einer STREAM*.BUN-Datei: alle Sektionen auf einmal geladen.
// ponytail: lädt alles statt nach den Grenzpolygonen zu streamen (track.md "Streaming");
// reicht für STREAML1RA auf XP-Testrechner, Streaming kommt, wenn Speicher oder Ladezeit drücken.
class City {
public:
    City(IDirect3DDevice9* device, TextureCache& textures, const std::string& stream_path);

    // Zeichnet alle Platzierungen, deren Mittelpunkt näher als max_distance an eye liegt.
    void draw(IDirect3DDevice9* device, const TextureCache& textures, Vec3 eye, float max_distance) const;

    // Höhe der nächstgelegenen Platzierung (grobe Bodenhöhe, bis die Kollision da ist).
    float height_near(Vec3 p) const;

    size_t section_count() const { return section_count_; }
    size_t model_count() const { return models_.size(); }
    size_t placement_count() const { return items_.size(); }

private:
    struct Item {
        const Model* model;
        Mat4 world;
        Vec3 center;
    };

    std::unordered_map<uint32_t, std::unique_ptr<Model>> models_;
    std::vector<Item> items_;
    size_t section_count_ = 0;
};

}  // namespace nfsu
