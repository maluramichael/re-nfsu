#include "gfx/world_shaders.h"

#include <cstring>
#include <stdexcept>

#include "core/log.h"
#include "platform/os.h"
#include "shaders/world_ps.h"
#include "shaders/world_vs.h"
#include "shaders/worldbone_ps.h"
#include "shaders/worldbone_vs.h"
#include "shaders/worldheadlight_ps.h"
#include "shaders/worldheadlight_vs.h"
#include "shaders/worldheadlightreflect_ps.h"
#include "shaders/worldheadlightreflect_vs.h"
#include "shaders/worldreflect_ps.h"
#include "shaders/worldreflect_vs.h"

namespace nfsu {
namespace {

// 24-Byte-Vertex der Stadt (world.efx VS_INPUT position, color, texcoord).
const D3DVERTEXELEMENT9 kWorldElements[] = {
    {0, 0, D3DDECLTYPE_FLOAT3, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0},
    {0, 12, D3DDECLTYPE_D3DCOLOR, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_COLOR, 0},
    {0, 16, D3DDECLTYPE_FLOAT2, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 0},
    D3DDECL_END()};

const D3DVERTEXELEMENT9 kLitElements[] = {{0, 0, D3DDECLTYPE_FLOAT3, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0},
                                          {0, 24, D3DDECLTYPE_D3DCOLOR, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_COLOR, 0},
                                          {0, 28, D3DDECLTYPE_FLOAT2, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 0},
                                          D3DDECL_END()};

// 60-Byte-Vertex (worldbone.efx VS_INPUT position, normal, color, texcoord, blendweight, blendindices).
const D3DVERTEXELEMENT9 kBoneElements[] = {
    {0, 0, D3DDECLTYPE_FLOAT3, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0},
    {0, 12, D3DDECLTYPE_FLOAT3, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_NORMAL, 0},
    {0, 24, D3DDECLTYPE_D3DCOLOR, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_COLOR, 0},
    {0, 28, D3DDECLTYPE_FLOAT2, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 0},
    {0, 36, D3DDECLTYPE_FLOAT3, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_BLENDWEIGHT, 0},
    {0, 48, D3DDECLTYPE_FLOAT3, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_BLENDINDICES, 0},
    D3DDECL_END()};

}  // namespace

WorldShadersD3D9::WorldShadersD3D9(IDirect3DDevice9* device, const std::array<uint32_t, 64>& ramp_texels) {
    programs_[World] = std::make_unique<ShaderProgram>(device, g_world_vs, g_world_ps);
    programs_[Reflect] = std::make_unique<ShaderProgram>(device, g_worldreflect_vs, g_worldreflect_ps);
    programs_[Headlight] = std::make_unique<ShaderProgram>(device, g_worldheadlight_vs, g_worldheadlight_ps);
    programs_[HeadlightReflect] =
        std::make_unique<ShaderProgram>(device, g_worldheadlightreflect_vs, g_worldheadlightreflect_ps);
    programs_[Bone] = std::make_unique<ShaderProgram>(device, g_worldbone_vs, g_worldbone_ps);
    if (FAILED(device->CreateVertexDeclaration(kWorldElements, world_decl_.put())) ||
        FAILED(device->CreateVertexDeclaration(kBoneElements, bone_decl_.put())) ||
        FAILED(device->CreateVertexDeclaration(kLitElements, lit_decl_.put())))
        throw std::runtime_error("Vertexdeklaration der Welt nicht anlegbar");

    // RampTexture_Create 0x40e560: CreateTexture(64, 1, 1 Stufe, 0, A8R8G8B8). Das Spiel nimmt D3DPOOL_MANAGED (1).
    if (FAILED(device->CreateTexture(64, 1, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, ramp_.put(), nullptr)))
        throw std::runtime_error("Scheinwerfer-Rampe nicht anlegbar");
    D3DLOCKED_RECT lr = {};
    if (FAILED(ramp_->LockRect(0, &lr, nullptr, 0))) throw std::runtime_error("Scheinwerfer-Rampe nicht sperrbar");
    std::memcpy(lr.pBits, ramp_texels.data(), sizeof(ramp_texels));
    ramp_->UnlockRect(0);
}

void WorldShadersD3D9::bind(IDirect3DDevice9* device, Program p) const {
    programs_[p]->bind(device);
}

bool WorldShadersD3D9::ensure_reflection_target(IDirect3DDevice9* device) {
    if (reflection_) return true;
    if (reflection_failed_) return false;
    if (FAILED(device->CreateTexture(kReflectionWidth, kReflectionHeight, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8,
                                     D3DPOOL_DEFAULT, reflection_.put(), nullptr)) ||
        FAILED(reflection_->GetSurfaceLevel(0, reflection_surface_.put())) ||
        FAILED(device->CreateDepthStencilSurface(kReflectionWidth, kReflectionHeight, D3DFMT_D24S8, D3DMULTISAMPLE_NONE,
                                                 0, TRUE, reflection_depth_.put(), nullptr))) {
        log_line("Straßenspiegelung: Ziel 320 x 240 nicht anlegbar, zeichne ohne");
        release_default_pool();
        reflection_failed_ = true;
        return false;
    }
    return true;
}

void WorldShadersD3D9::release_default_pool() {
    reflection_surface_.reset();
    reflection_depth_.reset();
    reflection_.reset();
}

}  // namespace nfsu
