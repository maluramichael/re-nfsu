#include "gfx/car_environment.h"

#include <stdexcept>

#include "gfx/draw_helpers.h"

namespace nfsu {

CarEnvironment::CarEnvironment(GfxDevice* device) : edge_(kEdge * render::picture_scale(device->look())) {
    render::CubeTextureDesc cd;
    cd.edge = uint32_t(edge_);
    cd.mip_levels = device->look() == render::Look::Enhanced ? 0 : 1;  // the original has one level
    cd.format = render::Format::BGRA8;
    cd.render_target = true;
    cube_ = device->create_cube_texture(cd);
    if (!cube_) throw std::runtime_error("Umgebungs-Cubemap nicht anlegbar (CreateCubeTexture)");
    depth_ = device->create_texture(render::target_desc(edge_, edge_, render::Format::Depth24Stencil8));
    if (!depth_) throw std::runtime_error("Tiefenfläche der Umgebungs-Cubemap nicht anlegbar");
    for (int face = 0; face < 6; ++face) {
        face_targets_[size_t(face)] =
            device->create_cube_render_target(cube_.get(), static_cast<render::CubeFace>(face), 0, depth_.get());
        if (!face_targets_[size_t(face)]) throw std::runtime_error("Umgebungs-Cubemap-Seite nicht anlegbar");
    }
}

void CarEnvironment::render(GfxDevice* device, Vec3 eye, const Mat4& camera_view, const DrawWorld& draw_world,
                            uint32_t clear_color, int quality) {
    const uint32_t mask = face_mask(quality, frame_++);
    if (!mask) return;
    const render::StateSnapshot saved = device->save_state();
    const Mat4 projection = face_projection();
    for (int face = 0; face < 6; ++face) {
        if (!(mask & (1u << face))) continue;
        device->set_render_target(face_targets_[size_t(face)].get());
        device->set_viewport({0, 0, edge_, edge_});
        device->clear(render::ClearPlanes::ColorDepth, clear_color);
        const Mat4 view = face_view(face, eye, camera_view);
        if (draw_world) draw_world(view, projection, face);
    }
    device->restore_state(saved);
    if (device->look() == render::Look::Enhanced) cube_->build_levels();
}
}  // namespace nfsu
