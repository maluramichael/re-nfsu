// What moves in the picture of the city: street props the race has moved (game/street_props.h) and the train.
#include "scene/city.h"

namespace nfsu {
namespace {

constexpr float kMovingReach = 9;   // m from the middle of a part of the train to its corners, own value
constexpr uint16_t kHidden = 0x10;  // placement flag, scene/world_view.h

}  // namespace

City::Placement* City::find_placement(int16_t section, int16_t index) {
    const auto it = sections_.find(section);
    if (it == sections_.end() || index < 0 || static_cast<size_t>(index) >= it->second.placements.size())
        return nullptr;
    return &it->second.placements[static_cast<size_t>(index)];
}

void City::pose_props(const std::vector<StreetPropPose>& poses) {
    for (const MovedProp& m : moved_props_)
        if (Placement* p = find_placement(m.section, m.index)) *p = m.original;
    moved_props_.clear();
    for (const StreetPropPose& pose : poses) {
        Placement* p = find_placement(pose.section, pose.placement);
        if (!p) continue;
        moved_props_.push_back({pose.section, pose.placement, *p});
        if (!pose.visible) {
            p->flags |= kHidden;
            continue;
        }
        p->world = pose.world;
        p->reflected = reflected_placement_matrix(pose.world);
        p->position = {pose.world.m[3][0], pose.world.m[3][1], pose.world.m[3][2]};
        const float r = sections_.at(pose.section).slots[p->slot].radius;
        p->lo = p->position - Vec3{r, r, r};
        p->hi = p->position + Vec3{r, r, r};
    }
}

void City::collect_moving(const CityView& view, const Frustum& frustum, const Frustum* headlight,
                          std::vector<DrawItem>& out) const {
    if (!view.moving_models) return;
    for (const MovingModel& moving : *view.moving_models) {
        const auto model = models_.find(moving.model);
        if (model == models_.end()) continue;
        const Vec3 middle{moving.world.m[3][0], moving.world.m[3][1], moving.world.m[3][2]};
        const Vec3 reach{kMovingReach, kMovingReach, kMovingReach};
        if (!frustum.intersects(middle - reach, middle + reach)) continue;
        const bool lit = headlight && headlight->intersects(middle - reach, middle + reach);
        out.push_back({model->second.get(), &moving.world, lit});
    }
}

}  // namespace nfsu
