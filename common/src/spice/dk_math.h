// Inline exp / expm1 for the double-precision solver (the junction currents' exponentials dominate its per-sample cost). glibc's exp is an out-of-line call with full special-case
// handling; on armhf and aarch64 this table-and-polynomial version is several times faster. exp(x) = 2^(k/64) * e^r, |r| <= ln2/128, 2^(k/64) from a 64-entry table and e^r by its
// Taylor polynomial to r^4: relative error about 4e-14. Single precision keeps the library's exp (expf is already fast). Arguments are clamped to +-700.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace dk {

struct ExpTable { double t[64]; ExpTable() { for (int i = 0; i < 64; ++i) t[i] = std::exp2(i / 64.0); } };
inline const ExpTable kExpTable;

inline double fexp(double x) {
    constexpr double kN = 64 / 0.69314718055994530942, kLn2N = 0.69314718055994530942 / 64;
    x = std::min(std::max(x, -700.0), 700.0);
    const double xn = x * kN; const int k = int(xn + (xn >= 0 ? 0.5 : -0.5)); const double r = x - double(k) * kLn2N;
    const double p = 1 + r * (1 + r * (0.5 + r * (1.0 / 6 + r * (1.0 / 24))));
    const uint64_t bits = uint64_t(int64_t(k >> 6) + 1023) << 52; double scale; std::memcpy(&scale, &bits, sizeof scale);
    return scale * kExpTable.t[k & 63] * p;
}
inline double fexpm1(double x) {
    if (std::fabs(x) < 1e-2) return x * (1 + x * (0.5 + x * (1.0 / 6 + x * (1.0 / 24 + x * (1.0 / 120)))));
    return fexp(x) - 1;
}
// log(1 + e) for e >= 0 without the library call: 1 + e = m 2^k (m in [sqrt(1/2), sqrt(2))), log m = 2 atanh(s), s = (m - 1) / (m + 1), |s| <= 0.1716,
// series to s^13 (relative error about 1e-12); small e by its Taylor series
inline double flog1p(double e) {
    if (e < 1e-3) return e * (1 - e * (0.5 - e * (1.0 / 3 - e * 0.25)));
    double x = 1.0 + e; uint64_t b; std::memcpy(&b, &x, sizeof b);
    int k = int((b >> 52) & 0x7ff) - 1023; b = (b & 0x000fffffffffffffULL) | 0x3ff0000000000000ULL; double m; std::memcpy(&m, &b, sizeof m);
    if (m > 1.41421356237309505) { m *= 0.5; ++k; }
    const double s = (m - 1) / (m + 1), s2 = s * s;
    const double lm = 2 * s * (1 + s2 * (1.0 / 3 + s2 * (1.0 / 5 + s2 * (1.0 / 7 + s2 * (1.0 / 9 + s2 * (1.0 / 11 + s2 * (1.0 / 13)))))));
    return lm + k * 0.69314718055994530942;
}
inline float fexp(float x) { return std::exp(x); }
inline float fexpm1(float x) { return std::expm1(x); }

}  // namespace dk
