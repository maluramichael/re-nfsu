#include "wall_overlay.h"

#include <algorithm>

#include "physics/track_collision.h"

namespace nfsu::app {

WallOverlay::WallOverlay(const TrackCollision& collision) {
    for (const CollisionPolygon& p : collision.data().polygons()) {
        if (!(p.flags & collision_flag::Wall)) continue;
        // Gelb: Wand mit endlicher Höhe, Rot: über die volle Höhe (Flag 4); Normale in Cyan.
        const uint32_t color = (p.flags & collision_flag::ZTimes4) ? 0xffff3030u : 0xffffe040u;
        Vec3 v[4];
        float base = 1e30f;
        for (int i = 0; i < p.vertex_count; ++i) {
            v[i] = p.v[i];
            float z = 0;
            if (collision.ground_height_at(v[i].x, v[i].y, z)) base = (std::min)(base, z);
        }
        if (base > 1e29f) base = 0;
        for (int i = 0; i < p.vertex_count; ++i) v[i].z = std::clamp(v[i].z, base - 0.5f, base + 3.0f);
        for (int i = 0; i < p.vertex_count; ++i) {
            const Vec3 a = v[i], b = v[(i + 1) % p.vertex_count];
            lines_.push_back({a.x, a.y, a.z, color});
            lines_.push_back({b.x, b.y, b.z, color});
        }
        Vec3 c{};
        for (int i = 0; i < p.vertex_count; ++i) c = c + v[i];
        c = c * (1.0f / float(p.vertex_count));
        const Vec3 tip = c + p.normal * 1.5f;
        lines_.push_back({c.x, c.y, c.z, 0xff30ffffu});
        lines_.push_back({tip.x, tip.y, tip.z, 0xff30ffffu});
    }
}

void WallOverlay::draw(IDirect3DDevice9* device, Vec3 center, float radius) const {
    std::vector<Vertex> visible;
    const float r2 = radius * radius;
    for (size_t i = 0; i + 1 < lines_.size(); i += 2) {
        const float dx = lines_[i].x - center.x, dy = lines_[i].y - center.y;
        if (dx * dx + dy * dy > r2) continue;
        visible.push_back(lines_[i]);
        visible.push_back(lines_[i + 1]);
    }
    if (visible.empty()) return;
    const Mat4 identity = Mat4::identity();
    // NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange): D3DTS_WORLD ist 256, Makro des SDK
    device->SetTransform(D3DTS_WORLD, reinterpret_cast<const D3DMATRIX*>(&identity));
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
