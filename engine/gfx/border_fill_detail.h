#pragma once
// Shared layout helpers for the D3D9 and OpenGL border-fill implementations.
#include <cmath>
#include <vector>

#include "gfx/color.h"
#include "gfx/viewport.h"
#include "platform/os.h"

namespace nfsu::detail {

// Zwei Stufen statt einer: ein Schritt 1280 -> 32 mit linearem Filter tastet nur jedes 40. Pixel ab und flimmert.
constexpr UINT kBorderMidW = 160, kBorderMidH = 120, kBorderSmallW = 32, kBorderSmallH = 24;
constexpr uint32_t kBorderDarken = color_xrgb(96, 96, 96);  // eigene Festlegung: Rand deutlich dunkler als das Bild

// Bis zu vier Streifen um inner (links, rechts, oben, unten), geschnitten auf den Schirm.
inline std::vector<RECT> border_fill_strips(const ScreenRect& inner, int w, int h) {
    const LONG l = LONG(std::lround(inner.x)), t = LONG(std::lround(inner.y));
    const LONG r = LONG(std::lround(inner.x + inner.w)), b = LONG(std::lround(inner.y + inner.h));
    std::vector<RECT> out;
    auto add = [&](LONG x0, LONG y0, LONG x1, LONG y1) {
        if (x0 < 0) x0 = 0;
        if (y0 < 0) y0 = 0;
        if (x1 > w) x1 = w;
        if (y1 > h) y1 = h;
        if (x1 > x0 && y1 > y0) out.push_back({x0, y0, x1, y1});
    };
    add(0, 0, l, h);
    add(r, 0, w, h);
    add(l, 0, r, t);
    add(l, b, r, h);
    return out;
}

}  // namespace nfsu::detail
