// Quad of the occlusion query (engine/gfx/model.cpp, visible_share): only its pixels are counted.
#include "common.hlsli"

float4 main(float4 pos : POSITION) : POSITION {
    return mul(pos, ObjToClip);
}
