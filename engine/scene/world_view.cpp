#include "scene/world_view.h"

#include <cmath>

namespace nfsu {

uint32_t player_view_flags(bool reverse) {
    return view_flag::Always | view_flag::Player | (reverse ? view_flag::Backward : view_flag::Forward);
}

bool placement_visible(uint32_t view_flags, uint16_t placement_flags) {
    // 0x445eda..0x445eeb: mov dl,[view+0x84]; ax = flags ^ 0x60; test dl, al
    return (static_cast<uint8_t>(view_flags) & static_cast<uint8_t>(placement_flags ^ 0x60u)) == 0;
}

int projected_size(Vec3 eye, Vec3 forward, Vec3 position, float slot_radius, float focal_pixels) {
    const float r = slot_radius + 4.0f;  // 0x445f34: fld [0x6b780c] (4.0); fadd [slot+0x44]
    const Vec3 v = position - eye;
    if (dot(v, forward) < -r) return 0;  // 0x445e54: fcompp gegen -r
    const float d = std::sqrt(dot(v, v)) - r;
    const float size = d <= r ? focal_pixels : focal_pixels * r / d;  // 0x445e92..0x445ea8
    return static_cast<int>(size);                                    // _ftol, schneidet ab
}

int choose_lod(const int16_t min_size[6], const bool present[6], int size) {
    if (size <= 1) return -1;  // 0x445f4e: cmp eax, 1; jle
    for (int i = 0; i < 4; ++i)
        if (min_size[i] <= size && present[i]) return i;
    return -1;
}

std::vector<int16_t> wanted_sections(const TrackStream& stream, int boundary_index, bool first_round) {
    std::vector<int16_t> out = {2500, 2400, 2600, 2499};  // 0x444b6e..0x444b83
    for (int16_t id : stream.always) out.push_back(id);
    if (boundary_index >= 0)
        for (int16_t id : stream.boundaries[size_t(boundary_index)].sections) out.push_back(id);
    if (first_round)
        for (const StreamRow& row : stream.rows)
            if (row.preload) out.push_back(row.id);
    return out;
}

Mat4 world_view_matrix(Vec3 eye, Vec3 target) {
    // Eigene Basis, damit eine spätere Änderung an Mat4::look_at nichts doppelt umdreht.
    const Vec3 up{0, 0, 1};
    const Vec3 z = normalize(target - eye);  // vorn
    const Vec3 x = normalize(cross(z, up));  // rechts in der rechtshändigen Welt
    const Vec3 y = cross(x, z);              // oben
    Mat4 r = Mat4::identity();
    r.m[0][0] = x.x;
    r.m[1][0] = x.y;
    r.m[2][0] = x.z;
    r.m[0][1] = y.x;
    r.m[1][1] = y.y;
    r.m[2][1] = y.z;
    r.m[0][2] = z.x;
    r.m[1][2] = z.y;
    r.m[2][2] = z.z;
    r.m[3][0] = -dot(x, eye);
    r.m[3][1] = -dot(y, eye);
    r.m[3][2] = -dot(z, eye);
    return r;
}

Frustum::Frustum(const Mat4& m) {
    // Ebenen nach Gribb/Hartmann für Zeilenvektoren: Spalte 4 +- Spalte 1/2, nah = Spalte 3 (D3D z 0..w).
    auto col = [&](int c, int r) { return m.m[r][c]; };
    for (int r = 0; r < 4; ++r) {
        planes_[0][r] = col(3, r) + col(0, r);
        planes_[1][r] = col(3, r) - col(0, r);
        planes_[2][r] = col(3, r) + col(1, r);
        planes_[3][r] = col(3, r) - col(1, r);
        planes_[4][r] = col(2, r);
        planes_[5][r] = col(3, r) - col(2, r);
    }
}

bool Frustum::intersects(Vec3 lo, Vec3 hi) const {
    for (const float* p : planes_) {
        const float x = p[0] >= 0 ? hi.x : lo.x;
        const float y = p[1] >= 0 ? hi.y : lo.y;
        const float z = p[2] >= 0 ? hi.z : lo.z;
        if (p[0] * x + p[1] * y + p[2] * z + p[3] < 0) return false;
    }
    return true;
}

}  // namespace nfsu
