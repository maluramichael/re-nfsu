#pragma once
// The states of render/types.h in the words of Direct3D 9.
#include <d3d9.h>

#include <cstdint>

#include "render/types.h"

namespace nfsu::render::d3d9 {

inline D3DBLEND d3d_blend(BlendFactor f) {
    switch (f) {
        case BlendFactor::Zero:
            return D3DBLEND_ZERO;
        case BlendFactor::One:
            return D3DBLEND_ONE;
        case BlendFactor::SrcAlpha:
            return D3DBLEND_SRCALPHA;
        case BlendFactor::InvSrcAlpha:
            return D3DBLEND_INVSRCALPHA;
        case BlendFactor::BlendFactor:
            return D3DBLEND_BLENDFACTOR;
        case BlendFactor::InvBlendFactor:
            return D3DBLEND_INVBLENDFACTOR;
    }
    return D3DBLEND_ONE;
}

inline DWORD d3d_compare(CompareFunc f) {
    return DWORD(f) + D3DCMP_NEVER;  // same order
}
static_assert(int(CompareFunc::Always) + D3DCMP_NEVER == D3DCMP_ALWAYS && int(CompareFunc::Equal) + 1 == D3DCMP_EQUAL,
              "CompareFunc has the order of D3DCMPFUNC");

// The front of a face is wound clockwise on the screen.
inline DWORD d3d_cull(CullMode c) {
    if (c == CullMode::None) return D3DCULL_NONE;
    return c == CullMode::Front ? D3DCULL_CW : D3DCULL_CCW;
}

inline DWORD d3d_filter(Filter f) {
    return f == Filter::Linear ? D3DTEXF_LINEAR : D3DTEXF_POINT;
}

inline DWORD d3d_mip_filter(MipFilter f) {
    return f == MipFilter::None ? D3DTEXF_NONE : f == MipFilter::Linear ? D3DTEXF_LINEAR : D3DTEXF_POINT;
}

inline DWORD d3d_address(AddressMode a) {
    return a == AddressMode::Clamp ? D3DTADDRESS_CLAMP : D3DTADDRESS_WRAP;
}

struct Primitives {
    D3DPRIMITIVETYPE type;
    UINT count;
};
inline Primitives primitives(PrimitiveTopology t, uint32_t vertices) {
    switch (t) {
        case PrimitiveTopology::TriangleList:
            return {D3DPT_TRIANGLELIST, vertices / 3};
        case PrimitiveTopology::TriangleStrip:
            return {D3DPT_TRIANGLESTRIP, vertices > 2 ? vertices - 2 : 0};
        case PrimitiveTopology::TriangleFan:
            return {D3DPT_TRIANGLEFAN, vertices > 2 ? vertices - 2 : 0};
        case PrimitiveTopology::LineList:
            return {D3DPT_LINELIST, vertices / 2};
    }
    return {D3DPT_TRIANGLELIST, 0};
}

}  // namespace nfsu::render::d3d9
