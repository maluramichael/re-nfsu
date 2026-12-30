#pragma once
// Umgebungs-Cubemap der Autos (EnvMapTex in car.efx). Wie Speed.exe:
//  - ReflectionCube_Create 0x40b340: CreateCubeTexture mit Kante [0x702a84] = 128, eine Stufe, RENDERTARGET,
//    Format [0x702a88] = 21 (A8R8G8B8), je Seite eine Tiefenfläche [0x702a8c] = 75 (D24S8).
//  - Effect_SetEnvMapTexture 0x40eb30 bindet sie an EnvMapTex.
//  - Die Seiten hängen an der Kamera, nicht an der Welt (View_BuildMatrices 0x40ad60 baut die sechs Seitenkameras
//    aus der Hauptkamera): car.efx schlägt mit dem Spiegelvektor im Ansichtsraum nach (t0 = refl * WorldView).
//  - Into the sides go the world (graphics level >= 2, [0x700e78]) and the flares of the street lamps, never a car, its
//    lights or particles (RenderFrameMain 0x409580, loop 0x40967c..0x40975d). The caller draws the world.
#include <functional>

#include <array>
#include <memory>
#include "core/math.h"
#include "gfx/gfx_device.h"
#include "platform/os.h"
#include "render/device.h"

namespace nfsu {

class CarEnvironment {
public:
    static constexpr int kEdge = 128;  // [0x702a84], original look

    explicit CarEnvironment(GfxDevice* device);
    int edge() const { return edge_; }

    // Face mask of one frame for the original Car Reflection Update Rate [0x700e74]:
    //   0 off, 1 one face per frame, 2 three faces from the 4-row cycle 0x702ac0, 3 all six faces.
    // The faces hang on the camera, so at rate 1 and 2 only the scheduled faces are redrawn; the others keep
    // their last picture, as in View_BuildMatrices 0x40ad60.
    static uint32_t face_mask(int quality, uint32_t frame);

    // Redraws the faces of face_mask(quality, frame) in both backends (default: all six every call, NFS-6343).
    // draw_world(view, projection, face) draws the world with the given matrices (no cars).
    // Render target, depth surface and viewport are restored afterwards.
    using DrawWorld = std::function<void(const Mat4& view, const Mat4& projection, int face)>;
    void render(GfxDevice* device, Vec3 eye, const Mat4& camera_view, const DrawWorld& draw_world, uint32_t clear_color,
                int quality = 3);

    GfxCubeTexture* texture() const;

    // Ansicht einer Seite (D3DCUBEMAP_FACES-Reihenfolge +X, -X, +Y, -Y, +Z, -Z) im Ansichtsraum der Kamera:
    // Welt -> Kamera (ohne Verschiebung, Auge im Ursprung) -> Seitenkamera nach den D3D-Cubemap-Regeln.
    static Mat4 face_view(int face, Vec3 eye, const Mat4& camera_view);
    // 90 Grad, quadratisch. Nah- und Fernebene vermutet (die Projektion der Spiegelansichten ist nicht gelesen).
    static Mat4 face_projection();

private:
    std::unique_ptr<render::CubeTexture> cube_;
    std::unique_ptr<render::Texture> depth_;
    std::array<std::unique_ptr<render::RenderTarget>, 6> face_targets_;
    int edge_;
    uint32_t frame_ = 0;
};

}  // namespace nfsu
