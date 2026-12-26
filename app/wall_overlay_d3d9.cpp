#include "wall_overlay.h"

namespace nfsu::app {

void WallOverlay::draw_visible(GfxDevice* device, const std::vector<Vertex>& visible, const Mat4& view,
                               const Mat4& projection) const {
    const Mat4 identity = Mat4::identity();
    // NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange): D3DTS_WORLD ist 256, Makro des SDK
    device->SetTransform(D3DTS_WORLD, reinterpret_cast<const D3DMATRIX*>(&identity));
    device->SetTransform(D3DTS_VIEW, reinterpret_cast<const D3DMATRIX*>(&view));
    device->SetTransform(D3DTS_PROJECTION, reinterpret_cast<const D3DMATRIX*>(&projection));
    device->SetTexture(0, nullptr);
    device->SetRenderState(D3DRS_LIGHTING, FALSE);
    device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    device->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
    device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG2);
    device->SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
    device->SetFVF(D3DFVF_XYZ | D3DFVF_DIFFUSE);
    device->DrawPrimitiveUP(D3DPT_LINELIST, UINT(visible.size() / 2), visible.data(), sizeof(Vertex));
    device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE);
    device->SetRenderState(D3DRS_LIGHTING, TRUE);
}

}  // namespace nfsu::app
