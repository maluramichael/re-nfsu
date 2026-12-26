#pragma once
// Forward declaration and selected backend name for the world shaders.
namespace nfsu {

#if NFSU_D3D9
class WorldShadersD3D9;
using WorldShaders = WorldShadersD3D9;
#else
class WorldShadersGl;
using WorldShaders = WorldShadersGl;
#endif

}  // namespace nfsu
