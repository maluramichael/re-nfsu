#pragma once
#include <memory>
#include <vector>

#include "assets/solid.h"
#include "core/math.h"
#include "gfx/car_lighting.h"
#include "gfx/gfx_device.h"
#include "gfx/surface_look.h"
#ifdef _WIN32
#include <d3d9.h>
#include "gfx/com_ptr.h"
#else
#include "render/device.h"
#endif

namespace nfsu {

class ShaderProgram;
class TextureCache;

// Was für alle Gruppen eines Teils gleich ist: Matrizen und Lichtaufbau im Teilraum (Speed.exe setzt sie je
// Warteschlangeneintrag: 0x410400 WorldViewProj/WorldView, 0x40f7c0 HarmonicCoeff/LocalEyePos).
struct CarDrawParams {
    Mat4 world;  // Teil -> Welt
    Mat4 view;
    Mat4 projection;
    CarLightRig rig;           // im Teilraum (build_car_light_rig mit world)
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

private:
#ifdef _WIN32
    ComPtr<IDirect3DVertexBuffer9> vertices_;
    ComPtr<IDirect3DIndexBuffer9> indices_;
    uint32_t vertex_count_ = 0;
#else
    std::unique_ptr<render::Buffer> vertices_;
    std::unique_ptr<render::Buffer> indices_;
#endif
    std::vector<MeshGroup> groups_;
};

#ifdef _WIN32
// Vertex- und Pixelshader von car.efx (shaders/car.vs.hlsl, car.ps.hlsl) für ein Gerät.
std::unique_ptr<ShaderProgram> make_car_program(IDirect3DDevice9* device);

// Bindet car.efx und die Zustände aus der Technik "car" (Sampler: diffusemap WRAP/LINEAR, Cubemap CLAMP/LINEAR).
// environment = nullptr: keine Spiegelung.
void begin_car_pass(IDirect3DDevice9* device, const ShaderProgram& program, IDirect3DCubeTexture9* environment);
// Setzt alles zurück, was begin_car_pass und draw ändern, damit gfx/Model und die Stadt unverändert weiterzeichnen.
void end_car_pass(IDirect3DDevice9* device);
#else
// Native car pass: binds the environment cube for the groups drawn until end_car_pass. Pipelines are created on
// demand from the group state (opaque/translucent, alpha test).
void begin_car_pass(GfxDevice* device, GfxCubeTexture* environment);
void end_car_pass(GfxDevice* device);
#endif

}  // namespace nfsu
