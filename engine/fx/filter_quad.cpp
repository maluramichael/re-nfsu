#include "fx/filter_quad.h"

#include <cstddef>

namespace nfsu::fx {

const std::array<DownsampleTap, 4> kDownsampleTaps = {{
    {0.25f, -0.5f, -0.5f},
    {0.25f, 0.5f, -0.5f},
    {0.25f, -0.5f, 0.5f},
    {0.25f, 0.5f, 0.5f},
}};

FilterQuad base_filter_quad() {
    static const float kPos[4][2] = {{-1, 1}, {1, 1}, {1, -1}, {-1, -1}};
    static const float kUv[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    FilterQuad q{};
    for (int i = 0; i < 4; ++i) {
        q[size_t(i)].x = kPos[i][0];
        q[size_t(i)].y = kPos[i][1];
        q[size_t(i)].z = 0;
        q[size_t(i)].color = 0xffffffffu;
        for (int t = 0; t < 4; ++t) {
            q[size_t(i)].uv[t][0] = kUv[i][0];
            q[size_t(i)].uv[t][1] = kUv[i][1];
        }
    }
    return q;
}

FilterQuad centred(FilterQuad quad, int target_width, int target_height) {
    for (FilterVertex& v : quad) {
        v.x -= 1.0f / float(target_width);
        v.y += 1.0f / float(target_height);
    }
    return quad;
}

FilterQuad downsample_quad(uint32_t source_width, uint32_t source_height) {
    FilterQuad q = base_filter_quad();
    // 0x40d47c..0x40d4b4: 1.0 / Breite, 1.0 / Höhe (vorzeichenlos über fild + 2^32 bei negativ).
    const float inv_w = 1.0f / float(source_width);
    const float inv_h = 1.0f / float(source_height);
    for (int k = 0; k < 4; ++k) {
        const float du = inv_w * kDownsampleTaps[size_t(k)].dx;
        const float dv = inv_h * kDownsampleTaps[size_t(k)].dy;
        for (FilterVertex& v : q) {
            v.uv[k][0] += du;
            v.uv[k][1] += dv;
        }
    }
    return q;
}

FilterQuad streak_quad(const std::array<float, 4>& v) {
    FilterQuad q = base_filter_quad();
    for (int k = 0; k < 4; ++k) {
        const float fk = float(k);
        q[0].uv[k][0] = -(fk * v[0]);
        q[0].uv[k][1] = -(fk * v[1]);
        q[1].uv[k][0] = 1.0f - fk * v[2];
        q[1].uv[k][1] = -(fk * v[1]);
        q[2].uv[k][0] = 1.0f - fk * v[2];
        q[2].uv[k][1] = 1.0f - fk * v[3];
        q[3].uv[k][0] = -(fk * v[0]);
        q[3].uv[k][1] = 1.0f - fk * v[3];
    }
    return q;
}

}  // namespace nfsu::fx
