#pragma once
// World shaders for Direct3D 9.
#include <array>
#include <cstdint>
#include <memory>

#include <d3d9.h>

#include "core/math.h"
#include "gfx/com_ptr.h"
#include "gfx/shader.h"

namespace nfsu {

// Die Weltdarstellung des Spiels als Shader (Technik 0 jeder .efx; Effects_CreateAll 0x40e180 nimmt die erste
// gültige Technik, auf jeder Shader-Model-2-Karte die Shader-Technik) und ihre Zusatzressourcen:
//   world, worldreflect, worldheadlight, worldheadlightreflect, worldbone (shaders/world*.hlsl),
//   die Rampe 64 x 1 für den Scheinwerfer (RampTexture_Create 0x40e560, 0x71abb4),
//   das Ziel der Straßenspiegelung 320 x 240 (SceneRTCreate 0x40a890: Format [0x702a94] = 0x15 A8R8G8B8,
//   Tiefe [0x702a98] = 0x4b D24S8, beide aus dem Abbild).
// Ziel und Tiefe liegen in D3DPOOL_DEFAULT und müssen vor IDirect3DDevice9::Reset freigegeben werden
// (release_default_pool), danach legt ensure_reflection_target sie neu an.
class WorldShadersD3D9 {
public:
    // ramp_texels: Inhalt der Rampe (scene/world_effects.h headlight_ramp_texels).
    WorldShadersD3D9(IDirect3DDevice9* device, const std::array<uint32_t, 64>& ramp_texels);

    enum Program { World, Reflect, Headlight, HeadlightReflect, Bone, ProgramCount };
    void bind(IDirect3DDevice9* device, Program p) const;

    IDirect3DVertexDeclaration9* world_declaration() const { return world_decl_.get(); }
    IDirect3DVertexDeclaration9* bone_declaration() const { return bone_decl_.get(); }
    // 36-Byte-Vertex (Format der Autos) mit den Eingängen von world.efx: Position, Farbe +24, UV +28.
    IDirect3DVertexDeclaration9* lit_declaration() const { return lit_decl_.get(); }
    IDirect3DTexture9* headlight_ramp() const { return ramp_.get(); }

    // Spiegelziel; false, wenn es nicht angelegt werden kann (dann zeichnet die Stadt ohne Spiegelung).
    bool ensure_reflection_target(IDirect3DDevice9* device);
    IDirect3DTexture9* reflection_texture() const { return reflection_.get(); }
    IDirect3DSurface9* reflection_surface() const { return reflection_surface_.get(); }
    IDirect3DSurface9* reflection_depth() const { return reflection_depth_.get(); }
    void release_default_pool();

    static constexpr UINT kReflectionWidth = 0x140, kReflectionHeight = 0xf0;

private:
    std::unique_ptr<ShaderProgram> programs_[ProgramCount];
    ComPtr<IDirect3DVertexDeclaration9> world_decl_, bone_decl_, lit_decl_;
    ComPtr<IDirect3DTexture9> ramp_;
    ComPtr<IDirect3DTexture9> reflection_;
    ComPtr<IDirect3DSurface9> reflection_surface_, reflection_depth_;
    bool reflection_failed_ = false;
};
}  // namespace nfsu
