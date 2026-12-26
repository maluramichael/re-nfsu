#include "scene/city.h"

#include <algorithm>
#include <cstring>
#include <functional>

#include "assets/texture_material.h"
#include "core/log.h"
#include "gfx/shader.h"
#include "gfx/texture_cache.h"
#include "gfx/world_shaders.h"
#include "platform/os.h"
#include "scene/city_detail.h"
#include "scene/world_effects.h"

namespace nfsu {
using city_detail::FlareVertex;
using city_detail::program_of;
using city_detail::to_local;
namespace {
// RenderQueue_BindMaterial 0x40f43c: mov esi, 0xaa als ALPHAREF, wenn Texturrecord +0x55 == 1.
constexpr DWORD kWorldAlphaRef = 0xaa;
void set_sampler(GfxDevice* d, DWORD stage, D3DTEXTUREADDRESS address) {
    d->SetSamplerState(stage, D3DSAMP_ADDRESSU, address);
    d->SetSamplerState(stage, D3DSAMP_ADDRESSV, address);
    d->SetSamplerState(stage, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
    d->SetSamplerState(stage, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
    d->SetSamplerState(stage, D3DSAMP_MIPFILTER, D3DTEXF_LINEAR);
}
}  // namespace

void City::render_commands(GfxDevice* device, const FrameState& f, WorldPass pass, bool reflection_pass,
                           bool depth_test, bool depth_write) {
    (void)depth_test;
    (void)depth_write;
    int program = -1;
    const Mat4* bound_world = nullptr;
    const Model* bound_model = nullptr;
    GfxTexture* bound_texture = nullptr;
    bool texture_valid = false;
    bool alpha_ref_set = false;
    int alpha_test = -1;
    int blend_mode = -1;
    UvOffset bound_uv;
    bool uv_valid = false;
    for (const DrawCommand& c : commands_) {
        if (!c.model || !c.world || !c.group) continue;
        const Model& m = *c.model;
        const WorldShaders::Program prog = static_cast<WorldShaders::Program>(c.program);
        if (int(prog) != program) {
            shaders_->bind(device, prog);
            program = int(prog);
            bound_world = nullptr;
            uv_valid = false;
            // Sampler wie die sampler_state-Blöcke der .efx.
            set_sampler(device, 0, D3DTADDRESS_WRAP);
            if (prog == WorldShaders::Reflect) {
                device->SetTexture(1, reflection_pass ? nullptr : f.reflection);
                set_sampler(device, 1, D3DTADDRESS_WRAP);
            } else if (prog == WorldShaders::Headlight || prog == WorldShaders::HeadlightReflect) {
                device->SetTexture(1, f.headlight_texture);
                set_sampler(device, 1, D3DTADDRESS_CLAMP);
                device->SetTexture(2, shaders_->headlight_ramp());
                set_sampler(device, 2, D3DTADDRESS_CLAMP);
                if (prog == WorldShaders::HeadlightReflect) {
                    device->SetTexture(3, reflection_pass ? nullptr : f.reflection);
                    set_sampler(device, 3, D3DTADDRESS_WRAP);
                }
                set_ps_vector(device, 0, kHeadlightColor[0], kHeadlightColor[1], kHeadlightColor[2],
                              kHeadlightColor[3]);
            } else if (prog == WorldShaders::Bone) {
                // Ruhehaltung: alle Knochen Einheitsmatrix. Diese Konstanten sind für alle Bone-Objekte gleich
                // und werden erst beim nächsten Programmwechsel überschrieben.
                set_vs_vector(device, 5, 0.5f, 0.5f, 0.5f, 0.5f);
                for (UINT r = 6; r < 15; ++r) set_vs_vector(device, r, 0, 0, 0, 0);
                set_vs_vector(device, 15, 1, 1, 1, 0.5f);
                set_vs_vector(device, 16, 0, 0, 0, 0);
                for (UINT b = 0; b < 16; ++b) set_vs_matrix(device, 17 + b * 4, Mat4::identity());
            }
        }
        if (&m != bound_model) {
            m.bind_buffers(device);
            device->SetVertexDeclaration(m.skinned()                              ? shaders_->bone_declaration()
                                         : m.vertex_stride() == solid_stride::Car ? shaders_->lit_declaration()
                                                                                  : shaders_->world_declaration());
            bound_model = &m;
        }
        if (c.world != bound_world) {
            set_vs_matrix(device, 0, *c.world * f.view_projection);  // 0x410400: Welt * Ansicht +0x80
            if (prog == WorldShaders::Headlight || prog == WorldShaders::HeadlightReflect)
                set_vs_matrix(device, 5, headlight_texture_matrix(*c.world, f.headlight_vp));
            if (prog == WorldShaders::Bone) {
                // HarmonicCoeff, DiffuseMin und DiffuseRange setzt im Spiel CarRender_LitBodyPathA (0x446730)
                // aus Lichtern der Strecke; hier Annahme: gleichmäßiges Grau 0.5, damit Licht * Textur * 2
                // die Textur ergibt.
                const Vec3 le = to_local(*c.world, f.eye);
                set_vs_vector(device, 4, le.x, le.y, le.z, 1);
            }
            bound_world = c.world;
        }
        // RenderQueue_BindMaterial 0x40f3d0: Alphatest, Mischen, Tiefe schreiben, UV-Verschiebung.
        if (!alpha_ref_set) {
            device->SetRenderState(D3DRS_ALPHAREF, kWorldAlphaRef);
            alpha_ref_set = true;
        }
        const bool want_alpha = c.material && c.material->alpha_test;
        if (alpha_test != int(want_alpha)) {
            device->SetRenderState(D3DRS_ALPHATESTENABLE, want_alpha ? TRUE : FALSE);
            alpha_test = int(want_alpha);
        }
        if (pass == WorldPass::Blended) {
            const int mode = c.material && c.material->blend == TextureBlend::Additive ? 2 : 1;
            if (blend_mode != mode) {
                device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
                device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
                device->SetRenderState(D3DRS_DESTBLEND, mode == 2 ? D3DBLEND_ONE : D3DBLEND_INVSRCALPHA);
                blend_mode = mode;
            }
        }
        if (prog == WorldShaders::World || prog == WorldShaders::Headlight) {
            // Nur Plätze 0 und 1 haben TextureOffset (0x40f590: cmp [effect], 0 / 1).
            UvOffset o;
            if (c.material && f.options.texture_animation) o = texture_scroll(*c.material, f.seconds);
            if (!uv_valid || o.u != bound_uv.u || o.v != bound_uv.v) {
                set_vs_vector(device, 4, o.u, o.v, 0, 0);
                bound_uv = o;
                uv_valid = true;
            }
        }
        auto remap = texture_remap_.find(c.texture_hash);
        GfxTexture* tex = f.textures->find(remap != texture_remap_.end() ? remap->second : c.texture_hash);
        if (!texture_valid || tex != bound_texture) {
            device->SetTexture(0, tex);
            bound_texture = tex;
            texture_valid = true;
        }
        m.draw_group(device, *c.group);
        ++stats_.groups_by_effect[size_t(c.effect)];
    }
}

void City::draw_lamp_batches(GfxDevice* device, const FrameState& f, const std::vector<FlareVertex>& verts,
                             const std::vector<uint32_t>& textures) {
    shaders_->bind(device, WorldShaders::World);
    device->SetVertexDeclaration(shaders_->world_declaration());
    set_sampler(device, 0, D3DTADDRESS_WRAP);
    set_vs_matrix(device, 0, f.view_projection);
    set_vs_vector(device, 4, 0, 0, 0, 0);
    // Aufeinanderfolgende Flares mit derselben Textur als eine Dreiecksliste: gleiche Dreiecke in gleicher
    // Reihenfolge, ein Zeichenaufruf statt einem je Flare.
    std::vector<FlareVertex> batch;
    batch.reserve(verts.size() / 2);
    for (size_t k = 0; k < textures.size();) {
        const uint32_t texture = textures[k];
        batch.clear();
        while (k < textures.size() && textures[k] == texture) {
            const FlareVertex* v = &verts[k * 4];
            batch.insert(batch.end(), {v[0], v[1], v[2], v[0], v[2], v[3]});
            ++k;
        }
        const TextureMaterial* mat = materials_.find(texture);
        const TextureBlend blend = mat ? mat->blend : TextureBlend::Additive;
        device->SetRenderState(D3DRS_ALPHATESTENABLE, mat && mat->alpha_test ? TRUE : FALSE);
        device->SetRenderState(D3DRS_ALPHABLENDENABLE, blend != TextureBlend::None ? TRUE : FALSE);
        device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
        device->SetRenderState(D3DRS_DESTBLEND, blend == TextureBlend::Additive ? D3DBLEND_ONE : D3DBLEND_INVSRCALPHA);
        device->SetTexture(0, f.textures->find(texture));
        device->DrawPrimitiveUP(D3DPT_TRIANGLELIST, UINT(batch.size() / 3), batch.data(), sizeof(FlareVertex));
    }
}

void City::restore_fixed_pipeline(GfxDevice* device) {
    unbind_shaders(device);
    for (DWORD s = 1; s < 4; ++s) {
        device->SetTexture(s, nullptr);
        device->SetSamplerState(s, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP);
        device->SetSamplerState(s, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP);
    }
    device->SetRenderState(D3DRS_ZENABLE, D3DZB_TRUE);
    device->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
    device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    device->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
    device->SetRenderState(D3DRS_ALPHAREF, 0x40);
    device->SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_GREATEREQUAL);
    device->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
}

void City::draw_renderer(GfxDevice* device, const TextureCache& textures, const CityView& view, FrameState& f,
                         const Frustum& frustum, const std::vector<int16_t>& ids, int boundary, float focal) {
    const int b = boundary;
    (void)textures;
    device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    device->SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_GREATEREQUAL);

    // 1. Straßenspiegelung (0x409580 Anfang): Ziel 320 x 240 wählen und schwarz löschen (SceneRTSelect 0x40abd0:
    //    Clear(0, 0, 7, 0xff000000, 1.0, 0)). Bei ROADREFLECTION >= 2 Welt und Autos, dann Lampen-Flares (Modus 2).
    if (view.options.road_reflection && has_track_ && shaders_->ensure_reflection_target(device)) {
        ComPtr<IDirect3DSurface9> old_target, old_depth;
        device->GetRenderTarget(0, old_target.put());
        device->GetDepthStencilSurface(old_depth.put());
        D3DVIEWPORT9 old_vp = {};
        device->GetViewport(&old_vp);
        device->SetRenderTarget(0, shaders_->reflection_surface());
        device->SetDepthStencilSurface(shaders_->reflection_depth());
        const D3DVIEWPORT9 vp = {0, 0, WorldShaders::kReflectionWidth, WorldShaders::kReflectionHeight, 0.0f, 1.0f};
        device->SetViewport(&vp);
        device->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER | D3DCLEAR_STENCIL, 0xff000000, 1.0f, 0);

        FrameState rf = f;
        rf.headlight = false;  // Flag 0x200 gilt nur beim Einreihen der Spieleransicht
        if (view.options.road_reflection > 1) {
            reflected_items_.clear();
            collect(view, ids, reflection_view_flags((view.flags & 0x04) != 0), true, frustum, nullptr, focal,
                    reflected_items_, nullptr, nullptr, nullptr);
            stats_.reflected_placements = reflected_items_.size();
            device->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
            device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
            draw_items(device, rf, reflected_items_, WorldPass::Opaque, true);
            device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
            draw_items(device, rf, reflected_items_, WorldPass::Blended, true);
            device->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
            device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
            if (view.draw_reflected_cars) {
                restore_fixed_pipeline(device);
                view.draw_reflected_cars(device);
            }
        }
        device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
        stats_.reflected_flares = draw_lamp_flares(device, rf, b, 2);
        device->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
        device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);

        device->SetRenderTarget(0, old_target.get());
        device->SetDepthStencilSurface(old_depth.get());
        device->SetViewport(&old_vp);
        f.reflection = shaders_->reflection_texture();
    }

    // 2. Spieleransicht: Himmel, Welt (undurchsichtig, dann gemischt ohne Tiefe schreiben), Lampen-Flares ohne
    //    Tiefe schreiben (0x409a55.., ZWRITE 0 um LampFlares_Draw).
    if (view.sky && sky_ && has_track_) {
        draw_sky(device, f, view);
        stats_.sky = true;
    }
    device->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
    device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    draw_items(device, f, items_, WorldPass::Opaque, false);
    device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
    draw_items(device, f, items_, WorldPass::Blended, false);
    // 0x409580: nach der Welt die Autos (DrawRaceCarList, DrawShowcaseCarList), dann Emitter und Partikel, zuletzt
    // die Flares. Zeichnet der Aufrufer die Autos erst nach draw, verdecken sie Flares davor.
    if (view.draw_cars) {
        restore_fixed_pipeline(device);
        view.draw_cars(device);
        device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
        device->SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_GREATEREQUAL);
    }
    device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
    const std::function<void()> lamps = [&] { stats_.flares = draw_lamp_flares(device, f, b, 0); };
    if (view.flare_layer)
        view.flare_layer(lamps);
    else
        lamps();

    // Zustand für nachfolgende Zeichner (Auto) zurücksetzen.
    restore_fixed_pipeline(device);
    if (!keep_device_resources_) shaders_->release_default_pool();
}

void City::draw(GfxDevice* device, const TextureCache& textures, Vec3 eye, float max_distance) {
    CityView v;
    device->GetTransform(D3DTS_VIEW, reinterpret_cast<D3DMATRIX*>(&v.view));
    device->GetTransform(D3DTS_PROJECTION, reinterpret_cast<D3DMATRIX*>(&v.projection));
    D3DVIEWPORT9 vp = {};
    device->GetViewport(&vp);
    v.viewport_width = float(vp.Width);
    v.eye = eye;
    // Mat4::look_at legt die Blickachse in die dritte Spalte.
    v.forward = normalize({v.view.m[0][2], v.view.m[1][2], v.view.m[2][2]});
    v.flags = player_view_flags(false);
    v.max_distance = max_distance;
    draw(device, textures, v);
}
}  // namespace nfsu
