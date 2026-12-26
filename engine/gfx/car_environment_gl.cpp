#include "gfx/car_environment.h"

#include <stdexcept>

#include "gfx/native_render.h"

namespace nfsu {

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

void CarEnvironment::render(GfxDevice* device, Vec3 eye, const Mat4& camera_view, const DrawWorld& draw_world,
                            uint32_t clear_color) {
    const render::StateSnapshot saved = device->save_state();
    const Mat4 projection = face_projection();
    // One face per frame: the first six calls fill all faces, then each face refreshes every sixth frame.
    const int face = next_face_;
    next_face_ = (next_face_ + 1) % 6;
    device->set_render_target(face_targets_[size_t(face)].get());
    device->set_viewport({0, 0, int(edge_), int(edge_)});
    device->clear(render::ClearPlanes::ColorDepth, clear_color);
    const Mat4 view = face_view(face, eye, camera_view);
    if (draw_world) draw_world(view, projection, face);
    device->restore_state(saved);
}
}  // namespace nfsu
