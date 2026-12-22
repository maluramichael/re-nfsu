#pragma once
// Angle functions for everything that decides how a race runs (engine/game, engine/physics). A race amplifies the last
// bit of a float until a car hits a wall on one system and passes on the other, so both platforms have to round the
// same (NFS-4047, docs/race/same-on-all-platforms.md).
//
// Windows is the reference: sin, cos, atan2 and asin of its runtime give the correctly rounded float, those of macOS
// are off by one bit in 1 to 6 percent of the calls. The versions here compute in double (error below 1e-15) and round
// once, which gives the float of Windows. Windows keeps its runtime: the game sets the x87 unit to 24 bits, and MSVC
// computes parts of atan2_double there, which would lose the precision. tan and hypot come from here on both: tan of
// Windows rounds wrong now and then, hypot does with 24 bits. sqrt, fmod, floor, fabs and lround are exact in every
// runtime and stay std::.
#include <cmath>
#include <limits>

namespace nfsu::sim {

namespace detail {

constexpr double kHalfPi = 1.57079632679489661923;

// Taylor series for |x| <= pi/4, error below 1e-16.
inline double sin_series(double x) {
    const double q = x * x;
    double sum = 0;
    for (int n = 15; n >= 3; n -= 2) sum = (sum + 1.0) * -q / double(n * (n - 1));
    return x * (1.0 + sum);
}
inline double cos_series(double x) {
    const double q = x * x;
    double sum = 0;
    for (int n = 16; n >= 2; n -= 2) sum = (sum + 1.0) * -q / double(n * (n - 1));
    return 1.0 + sum;
}

// Sine of x + quarter * pi/2.
inline double sin_quarters(float x, int quarter) {
    const double limited = std::fmod(double(x), 4.0 * kHalfPi);  // NaN for infinity
    if (!(std::fabs(limited) <= 4.0 * kHalfPi)) return std::numeric_limits<double>::quiet_NaN();
    const double turns = std::floor(limited / kHalfPi + 0.5);
    const double rest = limited - turns * kHalfPi;
    const int quadrant = (int(turns) + quarter) & 3;
    const double value = (quadrant & 1) ? cos_series(rest) : sin_series(rest);
    return (quadrant & 2) ? -value : value;
}

// Arc tangent for 0 <= x <= 1, error below 1e-16.
inline double atan_unit(double x) {
    const bool upper = x > 0.41421356237309503;  // tan(pi/8): the rest is at most that large on both sides
    const double t = upper ? (x - 1.0) / (x + 1.0) : x;
    const double q = t * t;
    double sum = 0;
    for (int n = 41; n >= 1; n -= 2) sum = 1.0 / double(n) - q * sum;
    return t * sum + (upper ? 0.5 * kHalfPi : 0.0);
}

inline double atan2_double(double y, double x) {
    if (std::isnan(x) || std::isnan(y)) return std::numeric_limits<double>::quiet_NaN();
    const double ax = std::fabs(x), ay = std::fabs(y);
    double angle = 0;
    if (ax > 0 || ay > 0) angle = ay > ax ? kHalfPi - atan_unit(ax / ay) : atan_unit(ay / ax);
    if (std::signbit(x)) angle = 2.0 * kHalfPi - angle;
    return std::signbit(y) ? -angle : angle;
}

}  // namespace detail

inline float tan(float x) {
    return float(detail::sin_quarters(x, 0) / detail::sin_quarters(x, 1));
}

inline float hypot(float x, float y) {
    return float(std::sqrt(double(x) * double(x) + double(y) * double(y)));
}

#ifdef _WIN32

using std::asin;
using std::atan2;
using std::cos;
using std::sin;

#else

inline float sin(float x) {
    return float(detail::sin_quarters(x, 0));
}
inline float cos(float x) {
    return float(detail::sin_quarters(x, 1));
}
inline float atan2(float y, float x) {
    return float(detail::atan2_double(y, x));
}
inline float asin(float x) {
    return float(detail::atan2_double(x, std::sqrt(1.0 - double(x) * double(x))));
}

#endif

}  // namespace nfsu::sim
