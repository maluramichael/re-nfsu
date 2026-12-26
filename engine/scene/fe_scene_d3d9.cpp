#include "scene/fe_scene.h"

#include "fx/effects_renderer.h"
#include "gfx/com_ptr.h"
#include "gfx/shader.h"
#include "gfx/texture_cache.h"
#include "gfx/world_shaders.h"
#include "scene/fe_scene_detail.h"
#include "scene/world_effects.h"

namespace nfsu {
using namespace fe_detail;
namespace {

// Fixed function with the camera of the view, unlit.
void set_camera(GfxDevice* device, const FeView& view) {
    setup_fixed_function(device);
    device->SetVertexShader(nullptr);
    device->SetPixelShader(nullptr);
    device->SetRenderState(D3DRS_LIGHTING, FALSE);
    device->SetTransform(D3DTS_VIEW, reinterpret_cast<const D3DMATRIX*>(&view.view));
    device->SetTransform(D3DTS_PROJECTION, reinterpret_cast<const D3DMATRIX*>(&view.projection));
}

}  // namespace

void FrontEndScene::draw(GfxDevice* device, const FeView& view) const {
    set_camera(device, view);  // kein Nebel im Frontend (Werte werden nie gelesen)
    if (sky_) {
        // Himmel zuerst mit Einheitsmatrix (CarOverlays_QueueByView, eigentlich der Himmel), ohne Tiefe.
        device->SetRenderState(D3DRS_ZENABLE, FALSE);
        sky_->draw(device, textures_, Mat4::identity(), &materials_);
        device->SetRenderState(D3DRS_ZENABLE, TRUE);
    }
    draw_road(device, {&segment_, kMainSides, reflection_}, view);
}

void FrontEndScene::draw_road(GfxDevice* device, const RoadPass& road, const FeView& view) const {
    const Mat4 view_projection = view.view * view.projection;
    for (const WorldPass pass : {WorldPass::Opaque, WorldPass::Blended})
        for (int k = 0; k <= 2 * road.sides; ++k) {
            Mat4 world = Mat4::identity();
            world.m[3][0] = segment_x(k, road.sides);
            world.m[3][2] = kRoadZ;
            for (const auto& m : *road.models) {
                const bool wet =
                    road.reflection && mesh_effect(m->mesh_flags()) == WorldEffect::Reflect && m->vertex_stride() == 24;
                if (!wet) {
                    m->draw(device, textures_, world, &materials_, pass);
                    continue;
                }
                shaders_->bind(device, WorldShaders::Reflect);
                set_vs_matrix(device, 0, world * view_projection);
                draw_wet(device, *m, road.reflection, pass, world, view);
            }
        }
}

// worldreflect: texel * vertex colour * 2 + wetness (vertex and texel alpha) * mirror image.
void FrontEndScene::draw_wet(GfxDevice* device, const Model& model, GfxTexture* reflection, WorldPass pass,
                             const Mat4& world, const FeView& view) const {
    (void)world;
    (void)view;
    device->SetVertexDeclaration(shaders_->world_declaration());
    model.bind_buffers(device);
    device->SetTexture(1, reflection);
    for (DWORD stage = 0; stage < 2; ++stage)
        for (const D3DSAMPLERSTATETYPE filter : {D3DSAMP_MINFILTER, D3DSAMP_MAGFILTER, D3DSAMP_MIPFILTER})
            device->SetSamplerState(stage, filter, D3DTEXF_LINEAR);
    for (const MeshGroup& g : model.groups()) {
        const uint32_t hash = model.group_texture(g);
        const TextureMaterial* mat = materials_.find(hash);
        const bool blended = mat && mat->blend != TextureBlend::None;
        if (blended != (pass == WorldPass::Blended)) continue;
        device->SetRenderState(D3DRS_ALPHATESTENABLE, mat && mat->alpha_test ? TRUE : FALSE);
        device->SetRenderState(D3DRS_ALPHAREF, 0xaa);
        device->SetRenderState(D3DRS_ALPHABLENDENABLE, blended ? TRUE : FALSE);
        device->SetRenderState(D3DRS_ZWRITEENABLE, blended ? FALSE : TRUE);
        if (blended) {
            device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
            device->SetRenderState(D3DRS_DESTBLEND,
                                   mat->blend == TextureBlend::Additive ? D3DBLEND_ONE : D3DBLEND_INVSRCALPHA);
        }
        device->SetTexture(0, textures_.find(hash));
        model.draw_group(device, g);
    }
    device->SetTexture(1, nullptr);
    device->SetVertexShader(nullptr);
    device->SetPixelShader(nullptr);
    device->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
    device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    device->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
}

void FrontEndScene::draw_reflection(GfxDevice* device, const FeView& view, const std::function<void()>& draw_car) {
    reflection_ = nullptr;
    if (!wet_ || mirror_.empty() || !shaders_->ensure_reflection_target(device)) return;
    ComPtr<IDirect3DSurface9> old_target, old_depth;
    device->GetRenderTarget(0, old_target.put());
    device->GetDepthStencilSurface(old_depth.put());
    D3DVIEWPORT9 old_viewport = {};
    device->GetViewport(&old_viewport);
    device->SetRenderTarget(0, shaders_->reflection_surface());
    device->SetDepthStencilSurface(shaders_->reflection_depth());
    const D3DVIEWPORT9 vp = {0, 0, WorldShaders::kReflectionWidth, WorldShaders::kReflectionHeight, 0.0f, 1.0f};
    device->SetViewport(&vp);
    device->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, 0xff000000, 1.0f, 0);

    set_camera(device, view);
    draw_road(device, {&mirror_, kSideSides, nullptr}, view);
    if (draw_car) {
        setup_fixed_function(device);
        draw_car();
        device->SetVertexShader(nullptr);
        device->SetPixelShader(nullptr);
    }
    // Lamp flares in mode 2: at the mirrored height (record +0x1c = -z), 0x6b6358/5c.
    std::vector<fx::FlareLight> mirrored = lamps(kSideSides);
    for (fx::FlareLight& l : mirrored) l.position.z = -l.position.z;
    FeView target = view;
    target.width = float(WorldShaders::kReflectionWidth);
    std::vector<fx::FlareQuad> quads;
    add_flares(target, 2, mirrored, quads);
    flares_->draw_flares(device, quads, view.view * view.projection);

    device->SetRenderTarget(0, old_target.get());
    device->SetDepthStencilSurface(old_depth.get());
    device->SetViewport(&old_viewport);
    reflection_ = shaders_->reflection_texture();
}

void FrontEndScene::draw_environment(GfxDevice* device, const FeView& view) const {
    set_camera(device, view);
    draw_road(device, {&environment_, kSideSides, nullptr}, view);
    std::vector<fx::FlareQuad> quads;
    add_flares(view, 1, lamps(kSideSides), quads);
    flares_->draw_flares(device, quads, view.view * view.projection);
}

}  // namespace nfsu
