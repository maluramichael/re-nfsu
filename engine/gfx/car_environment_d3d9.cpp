#include "gfx/car_environment.h"

#include <stdexcept>

namespace nfsu {

CarEnvironment::CarEnvironment(GfxDevice* device, UINT edge) : edge_(edge) {
    if (FAILED(device->CreateCubeTexture(edge, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, cube_.put(),
                                         nullptr)))
        throw std::runtime_error("Umgebungs-Cubemap nicht anlegbar (CreateCubeTexture)");
    // Das Spiel legt je Seite eine Tiefenfläche an (0x71ab84); eine geteilte reicht, die Seiten entstehen nacheinander.
    if (FAILED(device->CreateDepthStencilSurface(edge, edge, D3DFMT_D24S8, D3DMULTISAMPLE_NONE, 0, TRUE, depth_.put(),
                                                 nullptr)))
        throw std::runtime_error("Tiefenfläche der Umgebungs-Cubemap nicht anlegbar");
}

void CarEnvironment::render(GfxDevice* device, Vec3 eye, const Mat4& camera_view, const DrawWorld& draw_world,
                            uint32_t clear_color) {
    ComPtr<IDirect3DSurface9> old_target, old_depth;
    device->GetRenderTarget(0, old_target.put());
    device->GetDepthStencilSurface(old_depth.put());
    D3DVIEWPORT9 old_viewport;
    device->GetViewport(&old_viewport);
    D3DMATRIX old_view, old_proj;
    device->GetTransform(D3DTS_VIEW, &old_view);
    device->GetTransform(D3DTS_PROJECTION, &old_proj);

    const Mat4 projection = face_projection();
    for (int face = 0; face < 6; ++face) {
        ComPtr<IDirect3DSurface9> surface;
        if (FAILED(cube_->GetCubeMapSurface(static_cast<D3DCUBEMAP_FACES>(face), 0, surface.put()))) continue;
        device->SetRenderTarget(0, surface.get());
        device->SetDepthStencilSurface(depth_.get());
        const D3DVIEWPORT9 vp = {0, 0, edge_, edge_, 0.0f, 1.0f};
        device->SetViewport(&vp);
        // SceneRTSelect 0x40abd0 löscht das Ziel beim Wechsel (RenderFrameMain übergibt 1 für jede Seite).
        device->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, clear_color, 1.0f, 0);
        const Mat4 view = face_view(face, eye, camera_view);
        device->SetTransform(D3DTS_VIEW, reinterpret_cast<const D3DMATRIX*>(&view));
        device->SetTransform(D3DTS_PROJECTION, reinterpret_cast<const D3DMATRIX*>(&projection));
        if (draw_world) draw_world(view, projection, face);
    }

    device->SetRenderTarget(0, old_target.get());
    device->SetDepthStencilSurface(old_depth.get());
    device->SetViewport(&old_viewport);
    device->SetTransform(D3DTS_VIEW, &old_view);
    device->SetTransform(D3DTS_PROJECTION, &old_proj);
}
}  // namespace nfsu
