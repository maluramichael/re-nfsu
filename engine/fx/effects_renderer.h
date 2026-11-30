#pragma once
// Zeichnet Partikel (Particles_DrawSystem 0x404110) und Lichtschein (0x5443f0 -> Renderqueue) mit dem Welt-Effekt
// (shaders/particle.*: Textur * Farbe * 2). Texturen: Partikel aus dem TPK von Global/INGAMEB.BUN, Lichtschein
// HEADLIGHTFLAREINNER/OUTER und HEADLIGHTGLOW aus Global/GLOBALB.BUN. Mischart und Alphatest kommen wie bei
// RenderQueue_BindMaterial 0x40f3d0 aus dem Texturrecord (+0x56: 2 = SRCALPHA/ONE, sonst SRCALPHA/INVSRCALPHA;
// +0x55 == 1: Alphatest, Referenz 0xaa).
// Partikel: Tiefentest an, Tiefe schreiben aus (0x4041ea ZWRITEENABLE 0, danach 0x40497c wieder 1), Mischen
// immer an (0x40488e SetRenderState(0x1b, 1) vor jedem DrawIndexedPrimitive), Dreiecksliste mit 300 Vierecken je
// Aufruf aus 30 wechselnden Puffern (0x7187b4 % 0x1e); hier ein Aufruf je Gruppe mit DrawIndexedPrimitiveUP.
#include <d3d9.h>

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "assets/texture_material.h"
#include "core/math.h"
#include "fx/lamp_flares.h"
#include "fx/particle_system.h"
#include "gfx/texture_cache.h"

namespace nfsu {
class ShaderProgram;
}

namespace nfsu::fx {

class EffectsRenderer {
public:
    EffectsRenderer(IDirect3DDevice9* device, const std::string& data_dir);
    ~EffectsRenderer();

    void draw_particles(IDirect3DDevice9* device, const std::vector<ParticleBatch>& batches, const Mat4& view_proj);
    void draw_flares(IDirect3DDevice9* device, const std::vector<FlareQuad>& quads, const Mat4& view_proj);

    size_t texture_count() const { return textures_.size(); }
    bool has_texture(uint32_t hash) const { return materials_.count(hash) != 0; }
    const TextureMaterial* material(uint32_t hash) const;

private:
    void bind_texture(IDirect3DDevice9* device, uint32_t hash, bool force_blend);

    TextureCache textures_;
    std::unordered_map<uint32_t, TextureMaterial> materials_;
    std::unique_ptr<ShaderProgram> shader_;
    std::vector<uint16_t> indices_;
};

}  // namespace nfsu::fx
