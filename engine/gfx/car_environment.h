#pragma once
// Umgebungs-Cubemap der Autos (EnvMapTex in car.efx). Wie Speed.exe:
//  - ReflectionCube_Create 0x40b340: CreateCubeTexture mit Kante [0x702a84] = 128, eine Stufe, RENDERTARGET,
//    Format [0x702a88] = 21 (A8R8G8B8), je Seite eine Tiefenfläche [0x702a8c] = 75 (D24S8).
//  - Effect_SetEnvMapTexture 0x40eb30 bindet sie an EnvMapTex.
//  - Die Seiten hängen an der Kamera, nicht an der Welt (View_BuildMatrices 0x40ad60 baut die sechs Seitenkameras
//    aus der Hauptkamera): car.efx schlägt mit dem Spiegelvektor im Ansichtsraum nach (t0 = refl * WorldView).
//  - In die Seiten kommt die Welt (bei Grafikstufe >= 2, [0x700e78]), Partikel und Lichtschein, nie ein Auto
//    (RenderFrameMain 0x409580, Schleife 0x40967c..0x40975d). Wer die Welt zeichnet, liefert der Aufrufer.
#include <d3d9.h>

#include <functional>

#include "core/math.h"
#include "gfx/com_ptr.h"

namespace nfsu {

class CarEnvironment {
public:
    static constexpr UINT kEdge = 128;  // [0x702a84]

    explicit CarEnvironment(IDirect3DDevice9* device, UINT edge = kEdge);

    // Zeichnet alle sechs Seiten (Grafikstufe 3: Tabelle 0x702ac0 Zeile 12, alle Seiten jedes Bild).
    // draw_world(view, projection, face) zeichnet die Welt mit den übergebenen Matrizen (ohne Autos).
    // Danach sind Renderziel, Tiefenfläche und Viewport wie vorher.
    using DrawWorld = std::function<void(const Mat4& view, const Mat4& projection, int face)>;
    void render(IDirect3DDevice9* device, Vec3 eye, const Mat4& camera_view, const DrawWorld& draw_world,
                D3DCOLOR clear_color);

    IDirect3DCubeTexture9* texture() const { return cube_.get(); }

    // Ansicht einer Seite (D3DCUBEMAP_FACES-Reihenfolge +X, -X, +Y, -Y, +Z, -Z) im Ansichtsraum der Kamera:
    // Welt -> Kamera (ohne Verschiebung, Auge im Ursprung) -> Seitenkamera nach den D3D-Cubemap-Regeln.
    static Mat4 face_view(int face, Vec3 eye, const Mat4& camera_view);
    // 90 Grad, quadratisch. Nah- und Fernebene vermutet (die Projektion der Spiegelansichten ist nicht gelesen).
    static Mat4 face_projection();

private:
    ComPtr<IDirect3DCubeTexture9> cube_;
    ComPtr<IDirect3DSurface9> depth_;
    UINT edge_;
};

}  // namespace nfsu
