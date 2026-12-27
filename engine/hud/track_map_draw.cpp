#include "hud/track_map.h"

#include <vector>

#include "gfx/color.h"
#include "gfx/draw_helpers.h"
#include "gfx/sprite.h"
#include "gfx/texture_cache.h"

namespace nfsu::hud {

struct TrackMapRenderer::MapState {
    std::unique_ptr<gfx::SpriteRenderer> sprite;
    std::vector<gfx::SpriteVertex> vertices;
    std::vector<gfx::SpriteVertex> icon_vertices;
    std::vector<MapVertex> map_polygon;
    std::vector<MapIcon> icons;
};

TrackMapRenderer::TrackMapRenderer(GfxDevice* device) : device_(device) {}
TrackMapRenderer::~TrackMapRenderer() = default;

void TrackMapRenderer::draw(const TrackMapView& view, const HudState& state, const TextureCache& textures,
                            uint32_t map_texture, const ScreenRect& screen) {
    if (!map_state_) {
        map_state_ = std::make_unique<MapState>();
        map_state_->sprite = std::make_unique<gfx::SpriteRenderer>(*device_, true, gfx::SpriteMode::Modulate2x);
    }
    const float sx = screen.w / 640.0f, sy = screen.h / 480.0f;
    const render::SamplerDesc sampler = gfx::clamp_sampler(render::Filter::Linear, render::MipFilter::Point);
    const render::StateSnapshot saved = device_->save_state();
    auto make_vertex = [&](const MapVertex& p, const uint8_t bgr[3]) {
        gfx::SpriteVertex v = {};
        v.x = screen.x + p.x * sx - 0.5f;
        v.y = screen.y + p.y * sy - 0.5f;
        v.z = 0;
        v.rhw = p.q;
        v.color = color_argb(uint8_t(p.alpha), bgr[2], bgr[1], bgr[0]);
        v.u = p.uq / p.q;
        v.v = p.vq / p.q;
        return v;
    };
    auto emit = [&](const std::vector<MapVertex>& poly, const uint8_t bgr[3], GfxTexture* tex) {
        if (poly.size() < 3) return;
        std::vector<gfx::SpriteVertex>& v = map_state_->vertices;
        v.resize(poly.size());
        for (size_t i = 0; i < poly.size(); ++i) v[i] = make_vertex(poly[i], bgr);
        map_state_->sprite->draw(tex, sampler, {v.data(), uint32_t(v.size()), render::PrimitiveTopology::TriangleFan});
    };
    const uint8_t grey[3] = {0x80, 0x80, 0x80};
    view.map_polygon(state, map_state_->map_polygon);
    emit(map_state_->map_polygon, grey, textures.find(map_texture));
    view.icons(state, map_state_->icons);
    GfxTexture* batch_texture = nullptr;
    auto flush_icons = [&]() {
        if (map_state_->icon_vertices.empty()) return;
        map_state_->sprite->draw(batch_texture, sampler,
                                 {map_state_->icon_vertices.data(), uint32_t(map_state_->icon_vertices.size())});
        map_state_->icon_vertices.clear();
    };
    for (const MapIcon& icon : map_state_->icons) {
        if (icon.poly.size() < 3) continue;
        GfxTexture* tex = textures.find(icon.texture);
        if (tex != batch_texture) {
            flush_icons();
            batch_texture = tex;
        }
        for (size_t i = 1; i + 1 < icon.poly.size(); ++i) {
            map_state_->icon_vertices.push_back(make_vertex(icon.poly[0], icon.bgr));
            map_state_->icon_vertices.push_back(make_vertex(icon.poly[i], icon.bgr));
            map_state_->icon_vertices.push_back(make_vertex(icon.poly[i + 1], icon.bgr));
        }
    }
    flush_icons();
    device_->restore_state(saved);
}
}  // namespace nfsu::hud
