#pragma once
#include <memory>
#include <vector>

#include "assets/solid.h"
#include "core/math.h"
#include "gfx/car_lighting.h"
#include "gfx/gfx_device.h"
#include "gfx/surface_look.h"
#include "render/device.h"

namespace nfsu {

class ShaderProgram;
class TextureCache;

// Was für alle Gruppen eines Teils gleich ist: Matrizen und Lichtaufbau im Teilraum (Speed.exe setzt sie je
// Warteschlangeneintrag: 0x410400 WorldViewProj/WorldView, 0x40f7c0 HarmonicCoeff/LocalEyePos).
struct CarDrawParams {
    Mat4 world;  // Teil -> Welt
    Mat4 view;
    Mat4 projection;
    CarLightRig rig;           // im Teilraum (sh_to_local, local_eye_position)
    bool reflections = false;  // Cubemap gebunden; sonst Envmap-Terme 0 wie Grafikstufe 0 (0x40fae0)
};

// Ein Auto-Solid auf der GPU (36-Byte-Vertex), gezeichnet mit car.efx (shaders/car.*.hlsl).
class CarMesh {
public:
    CarMesh(GfxDevice* device, const Solid& solid);

    static bool supports(const Solid& solid);
    size_t group_count() const { return groups_.size(); }

    // Zeichnet die Gruppen, deren looks[i].translucent == translucent_pass ist. looks hat je Gruppe einen Eintrag.
    // Vorher begin_car_pass, danach end_car_pass.
    void draw(GfxDevice* device, const TextureCache& textures, const CarDrawParams& params,
              const std::vector<SurfaceLook>& looks, bool translucent_pass) const;

    // Only the triangles of the opaque groups, with the pipeline that is bound.
    void draw_shape(GfxDevice* device, const std::vector<SurfaceLook>& looks) const;

private:
    std::unique_ptr<render::Buffer> vertices_;
    std::unique_ptr<render::Buffer> indices_;
    std::vector<MeshGroup> groups_;
};

// Native car pass: binds the environment cube for the groups drawn until end_car_pass. Pipelines are created on
// demand from the group state (opaque/translucent, alpha test).
void begin_car_pass(GfxDevice* device, GfxCubeTexture* environment);
void end_car_pass(GfxDevice* device);

}  // namespace nfsu
