#pragma once
// -walls: zeichnet die Wände der Streckenkollision (Flag 2) als Linien über die Stadt. Prüfhilfe, ob Kollision und
// Grafik zusammenpassen. Wände mit Flag 4 reichen über die volle Höhe (z -508..508); sie werden auf 3 m über
// dem Boden gekürzt.
#include <cstdint>
#include <memory>
#include <vector>

#include "core/math.h"
#include "gfx/gfx_device.h"

namespace nfsu {
class TrackCollision;
}

namespace nfsu::app {

class WallOverlay {
public:
    explicit WallOverlay(const TrackCollision& collision);
    ~WallOverlay();
    WallOverlay(const WallOverlay&) = delete;
    WallOverlay& operator=(const WallOverlay&) = delete;
    WallOverlay(WallOverlay&&) = delete;
    WallOverlay& operator=(WallOverlay&&) = delete;

    // What is drawn: the lines within radius around center, seen through view and projection.
    struct Window {
        const Mat4& view;
        const Mat4& projection;
        Vec3 center;
        float radius = 0;
    };
    void draw(GfxDevice* device, const Window& window) const;

private:
    struct Vertex {
        float x, y, z;
        uint32_t color;
    };
#if NFSU_D3D9
    static void draw_visible(GfxDevice* device, const std::vector<Vertex>& visible, const Window& window);
#else
    void draw_visible(GfxDevice* device, const std::vector<Vertex>& visible, const Window& window) const;
    struct NativeResources;
    struct NativeResourcesDeleter {
        void operator()(NativeResources* resources) const;
    };
#endif
    std::vector<Vertex> lines_;
#if !NFSU_D3D9
    mutable std::unique_ptr<NativeResources, NativeResourcesDeleter> native_;
#endif
};

}  // namespace nfsu::app
