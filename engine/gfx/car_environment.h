#pragma once
// Umgebungs-Cubemap der Autos (EnvMapTex in car.efx). Wie Speed.exe:
//  - ReflectionCube_Create 0x40b340: CreateCubeTexture mit Kante [0x702a84] = 128, eine Stufe, RENDERTARGET,
//    Format [0x702a88] = 21 (A8R8G8B8), je Seite eine Tiefenfläche [0x702a8c] = 75 (D24S8).
//  - Effect_SetEnvMapTexture 0x40eb30 bindet sie an EnvMapTex.
//  - Die Seiten hängen an der Kamera, nicht an der Welt (View_BuildMatrices 0x40ad60 baut die sechs Seitenkameras
//    aus der Hauptkamera): car.efx schlägt mit dem Spiegelvektor im Ansichtsraum nach (t0 = refl * WorldView).
//  - In die Seiten kommt die Welt (bei Grafikstufe >= 2, [0x700e78]), Partikel und Lichtschein, nie ein Auto
//    (RenderFrameMain 0x409580, Schleife 0x40967c..0x40975d). Wer die Welt zeichnet, liefert der Aufrufer.
#include <functional>

#include "core/math.h"
#include "gfx/gfx_device.h"
#include "platform/os.h"
#if NFSU_D3D9
#include <d3d9.h>
#include "gfx/com_ptr.h"
#else
#include <array>
#include <memory>
#include "render/device.h"
#endif

namespace nfsu {

class CarEnvironment {
public:
    static constexpr UINT kEdge = 128;  // [0x702a84]

    explicit CarEnvironment(GfxDevice* device, UINT edge = kEdge);

    // The native backend renders one cube face per call, cycling through all six (like the original
    // face-cycle table for g_ReflectionQuality 0x700e74): the first six calls fill every face, later
    // calls refresh one face. This keeps the environment reflection at a fraction of the city draw
    // calls. Windows still renders all six faces per call.
    // draw_world(view, projection, face) draws the world with the given matrices (no cars).
    // Render target, depth surface and viewport are restored afterwards.
    using DrawWorld = std::function<void(const Mat4& view, const Mat4& projection, int face)>;
    void render(GfxDevice* device, Vec3 eye, const Mat4& camera_view, const DrawWorld& draw_world,
                uint32_t clear_color);

    GfxCubeTexture* texture() const;

    // Ansicht einer Seite (D3DCUBEMAP_FACES-Reihenfolge +X, -X, +Y, -Y, +Z, -Z) im Ansichtsraum der Kamera:
    // Welt -> Kamera (ohne Verschiebung, Auge im Ursprung) -> Seitenkamera nach den D3D-Cubemap-Regeln.
    static Mat4 face_view(int face, Vec3 eye, const Mat4& camera_view);
    // 90 Grad, quadratisch. Nah- und Fernebene vermutet (die Projektion der Spiegelansichten ist nicht gelesen).
    static Mat4 face_projection();

private:
#if NFSU_D3D9
    ComPtr<IDirect3DCubeTexture9> cube_;
    ComPtr<IDirect3DSurface9> depth_;
#else
    std::unique_ptr<render::CubeTexture> cube_;
    std::unique_ptr<render::Texture> depth_;
    std::array<std::unique_ptr<render::RenderTarget>, 6> face_targets_;
    int next_face_ = 0;
#endif
    UINT edge_;
};

}  // namespace nfsu
