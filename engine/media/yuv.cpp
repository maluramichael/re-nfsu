#include "media/yuv.h"

namespace nfsu::media {
namespace {

inline uint32_t channel(int v) {
    return uint32_t(v < 0 ? 0 : (v > 255 ? 255 : v));
}

}  // namespace

void yuv_to_bgra(const YuvFrame& frame, uint8_t* dst, ptrdiff_t pitch_bytes) {
    const int half = frame.width / 2;
    for (int y = 0; y < frame.height; ++y) {
        const uint8_t* luma = frame.y.data() + size_t(y) * frame.width;
        const uint8_t* cb = frame.u.data() + size_t(y / 2) * half;
        const uint8_t* cr = frame.v.data() + size_t(y / 2) * half;
        uint32_t* out = reinterpret_cast<uint32_t*>(dst + y * pitch_bytes);
        for (int x = 0; x < frame.width; ++x) {
            // Festkomma mit 8 Nachkommabits: 298 = 255/219, 409/100/208/516 die BT.601-Faktoren.
            const int c = 298 * (luma[x] - 16) + 128;
            const int d = cb[x / 2] - 128;
            const int e = cr[x / 2] - 128;
            const uint32_t r = channel((c + 409 * e) >> 8);
            const uint32_t g = channel((c - 100 * d - 208 * e) >> 8);
            const uint32_t b = channel((c + 516 * d) >> 8);
            out[x] = 0xff000000u | (r << 16) | (g << 8) | b;
        }
    }
}

}  // namespace nfsu::media
