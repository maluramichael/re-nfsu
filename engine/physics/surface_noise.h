#pragma once
// Own deterministic road-roughness noise for the suspension.
//
// The original Speed.exe computes Noise2D_Value 0x441d80 from a frequency and
// amplitude in the surface row (+0x18/+0x1c) and a 16-value lattice at
// 0x7009d8. Copying those tables needs a separate table decision under the
// project policy, so this helper uses an own integer hash, bilinear
// interpolation and coarse surface families instead. The effect is similar,
// but the bump positions and exact heights are not those of the original.

namespace nfsu {

// Surface height offset in metres at (x, y) for a surface id. Smooth surfaces
// return 0.
float surface_noise(int surface, float x, float y);

}  // namespace nfsu
