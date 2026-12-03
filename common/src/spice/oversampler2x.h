// 2x oversampler: windowed-sinc half-band low-pass (Kaiser, 63 taps), used for interpolation and decimation. Same filter as plugin/src/DriveCircuits.cpp.
#pragma once
#include <cmath>

namespace dk {
struct Oversampler2x {
    static constexpr int kTaps = 63;
    double h[kTaps], up[kTaps] = {}, dn[kTaps] = {}; int upPos = 0, dnPos = 0;
    Oversampler2x() {
        const int M = kTaps - 1; const double beta = 8.0;
        auto i0 = [](double x) { double s = 1, t = 1; for (int k = 1; k < 30; ++k) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; } return s; };
        double sum = 0;
        for (int n = 0; n < kTaps; ++n) {
            double m = n - M / 2.0, sinc = (m == 0) ? 0.5 : std::sin(M_PI * 0.5 * m) / (M_PI * m);
            double r = 2.0 * n / M - 1.0, w = i0(beta * std::sqrt(std::max(0.0, 1 - r * r))) / i0(beta);
            h[n] = sinc * w; sum += h[n];
        }
        for (double& c : h) c /= sum;
    }
    double fir(double* buf, int& pos, double x) {
        buf[pos] = x; double s = 0; int p = pos;
        for (int n = 0; n < kTaps; ++n) { s += h[n] * buf[p]; if (--p < 0) p = kTaps - 1; }
        if (++pos == kTaps) pos = 0;
        return s;
    }
    void interpolate(double x, double& a, double& b) { a = 2 * fir(up, upPos, x); b = 2 * fir(up, upPos, 0.0); }
    double decimate(double a, double b) { fir(dn, dnPos, a); return fir(dn, dnPos, b); }
    void reset() { for (double& v : up) v = 0; for (double& v : dn) v = 0; upPos = dnPos = 0; }
};
}
