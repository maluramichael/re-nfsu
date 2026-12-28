#include "physics/body_touch.h"

namespace nfsu {
namespace {

constexpr int kSearchSteps = 6;  // halvings of the step for the moment of the first touch

// Mean of what the edges of b and the corners of a have in common. Both hulls in the axes of a.
Vec3 touch_point(const ConvexHull& a, const ConvexHull& b, const HullLines& b_lines, Vec3 dir) {
    Vec3 sum;
    int count = 0;
    for (const auto& [from, to] : b_lines)
        for (const Vec3& p : clip_to_hull({from, to}, a)) sum = sum + p, ++count;
    for (const Vec3& p : a.points)
        if (b.contains(p, 0)) sum = sum + p, ++count;
    return count ? sum * (1.0f / static_cast<float>(count)) : contact_point(a, b, dir);
}

}  // namespace

bool find_touch(const TouchBody& a, const TouchBody& b, float dt, BodyTouch& out) {
    const Vec3 apart = b.position - a.position;
    const float reach = a.hull.radius + b.hull.radius;
    if (dot(apart, apart) > reach * reach) return false;

    const Vec3 axes[3] = {a.to_local(b.axes[0]), a.to_local(b.axes[1]), a.to_local(b.axes[2])};
    out.motion = (b.velocity - a.velocity) * dt;
    auto hull_at = [&](float back) { return b.hull.placed(axes, a.to_local(apart - out.motion * back)); };
    HullPush push, unused;
    ConvexHull other = hull_at(0);
    if (!hull_overlap(a.hull, other, {}, push)) return false;

    float touching = 0;
    out.free = 1;
    out.came_in = !hull_overlap(a.hull, hull_at(1), {}, unused);
    for (int i = 0; out.came_in && i < kSearchSteps; ++i) {
        const float middle = (touching + out.free) * 0.5f;
        const ConvexHull tried = hull_at(middle);
        if (HullPush p; hull_overlap(a.hull, tried, {}, p))
            touching = middle, push = p, other = tried;
        else
            out.free = middle;
    }
    out.depth = push.depth;
    out.n = a.to_world(push.dir);

    const Vec3 between = apart - out.motion * touching;
    HullLines lines = b.lines;
    auto place = [&, offset = a.to_local(between)](Vec3 v) {
        return axes[0] * v.x + axes[1] * v.y + axes[2] * v.z + offset;
    };
    for (auto& [from, to] : lines) from = place(from), to = place(to);
    out.r_a = a.to_world(touch_point(a.hull, other, lines, push.dir));
    out.r_b = out.r_a - between;
    return true;
}

}  // namespace nfsu
