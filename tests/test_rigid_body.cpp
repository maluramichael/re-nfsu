// What cars and street props share: physics/rigid_body.
#include <cmath>
#include <cstdio>

#include "check.h"
#include "physics/rigid_body.h"

using namespace nfsu;
using nfsu::test::check;

// The formula of Speed.exe 1.4, 0x40bd40: x = normalize(x), z = normalize(x cross y), y = z cross x. The old z counts
// for nothing, worked out by hand.
NFSU_TEST(rigid_body_square_axes) {
    Vec3 axis[3] = {{2, 0, 0}, {0.3f, 3, 4}, {0.5f, 0, 1}};
    rigid::make_square(axis);
    const Vec3 expected[3] = {{1, 0, 0}, {0, 0.6f, 0.8f}, {0, -0.8f, 0.6f}};
    for (int k = 0; k < 3; ++k) {
        char got[96];
        std::snprintf(got, sizeof(got), "axis %d: %.7f %.7f %.7f", k, double(axis[k].x), double(axis[k].y),
                      double(axis[k].z));
        check(rigid::length(axis[k] - expected[k]) < 1e-6f, got);
    }
}
