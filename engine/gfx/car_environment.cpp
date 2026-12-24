#include "gfx/car_environment.h"

#include <stdexcept>

namespace nfsu {
namespace {

// D3DXMatrixLookAtLH mit Auge im Ursprung: x = oben x z, y = z x x (eigene Fassung, kein D3DX).
Mat4 look_lh(Vec3 forward, Vec3 up) {
    const Vec3 z = normalize(forward);
    const Vec3 x = normalize(cross(up, z));
    const Vec3 y = cross(z, x);
    Mat4 r = Mat4::identity();
    r.m[0][0] = x.x;
    r.m[1][0] = x.y;
    r.m[2][0] = x.z;
    r.m[0][1] = y.x;
    r.m[1][1] = y.y;
    r.m[2][1] = y.z;
    r.m[0][2] = z.x;
    r.m[1][2] = z.y;
    r.m[2][2] = z.z;
    return r;
}

}  // namespace

Mat4 CarEnvironment::face_view(int face, Vec3 eye, const Mat4& camera_view) {
    // D3D-Regeln je Seite (Blickrichtung, Oben) im Ansichtsraum; so trifft texCUBE(v) genau das Bild in Richtung v.
    static const Vec3 kForward[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    static const Vec3 kUp[6] = {{0, 1, 0}, {0, 1, 0}, {0, 0, -1}, {0, 0, 1}, {0, 1, 0}, {0, 1, 0}};
    Mat4 rotation = camera_view;
    rotation.m[3][0] = rotation.m[3][1] = rotation.m[3][2] = 0;
    Mat4 to_eye = Mat4::identity();
    to_eye.m[3][0] = -eye.x;
    to_eye.m[3][1] = -eye.y;
    to_eye.m[3][2] = -eye.z;
    return to_eye * rotation * look_lh(kForward[face], kUp[face]);
}

Mat4 CarEnvironment::face_projection() {
    return Mat4::perspective(3.14159265f * 0.5f, 1.0f, 0.5f, 3000.0f);
}

#ifdef _WIN32
CarEnvironment::CarEnvironment(GfxDevice* device, UINT edge) : edge_(edge) {
    if (FAILED(device->CreateCubeTexture(edge, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, cube_.put(),
                                         nullptr)))
        throw std::runtime_error("Umgebungs-Cubemap nicht anlegbar (CreateCubeTexture)");
    // Das Spiel legt je Seite eine Tiefenfläche an (0x71ab84); eine geteilte reicht, die Seiten entstehen nacheinander.
    if (FAILED(device->CreateDepthStencilSurface(edge, edge, D3DFMT_D24S8, D3DMULTISAMPLE_NONE, 0, TRUE, depth_.put(),
                                                 nullptr)))
        throw std::runtime_error("Tiefenfläche der Umgebungs-Cubemap nicht anlegbar");
}

GfxCubeTexture* CarEnvironment::texture() const {
    return cube_.get();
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
#else
CarEnvironment::CarEnvironment(GfxDevice* device, UINT edge) : edge_(edge) {
    render::CubeTextureDesc cd;
    cd.edge = edge;
    cd.mip_levels = 1;
    cd.format = render::Format::RGBA8;
    cd.render_target = true;
    cube_ = device->create_cube_texture(cd);
    if (!cube_) throw std::runtime_error("Umgebungs-Cubemap nicht anlegbar (CreateCubeTexture)");
    render::TextureDesc dd;
    dd.width = edge;
    dd.height = edge;
    dd.mip_levels = 1;
    dd.format = render::Format::Depth24Stencil8;
    dd.render_target = true;
    depth_ = device->create_texture(dd);
    if (!depth_) throw std::runtime_error("Tiefenfläche der Umgebungs-Cubemap nicht anlegbar");
    for (int face = 0; face < 6; ++face) {
        face_targets_[size_t(face)] =
            device->create_cube_render_target(cube_.get(), static_cast<render::CubeFace>(face), 0, depth_.get());
        if (!face_targets_[size_t(face)]) throw std::runtime_error("Umgebungs-Cubemap-Seite nicht anlegbar");
    }
}

GfxCubeTexture* CarEnvironment::texture() const {
    return cube_.get();
}

void CarEnvironment::render(GfxDevice* device, Vec3 eye, const Mat4& camera_view, const DrawWorld& draw_world,
                            uint32_t clear_color) {
    const render::StateSnapshot saved = device->save_state();
    const Mat4 projection = face_projection();
    // One face per frame: the first six calls fill all faces, then each face refreshes every sixth frame.
    const int face = next_face_;
    next_face_ = (next_face_ + 1) % 6;
    device->set_render_target(face_targets_[size_t(face)].get());
    device->set_viewport({0, 0, int(edge_), int(edge_)});
    device->clear(true, true, false, clear_color, 1.0, 0);
    const Mat4 view = face_view(face, eye, camera_view);
    if (draw_world) draw_world(view, projection, face);
    device->restore_state(saved);
}
#endif

}  // namespace nfsu
