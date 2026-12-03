// A stereo delay for aligning a dry signal with a processed one: fractional (16-tap Kaiser-windowed sinc) from 8 samples up, whole samples below.
// A change of delay is cross-faded over 256 samples.
#pragma once
#include <algorithm>
#include <cmath>

namespace dry {

constexpr int kLen = 2048, kTaps = 16, kXfade = 256;

struct Tap {
    double d = 0; int base = 0, n = 1; float h[kTaps] = {1};
    void set(double delay) {
        d = std::clamp(delay, 0.0, (double)(kLen - kTaps - 2));
        if (d < 8.0) { n = 1; base = (int)std::lround(d); h[0] = 1; return; }
        const int whole = (int)std::floor(d); const double f = d - whole;
        if (f < 1e-6) { n = 1; base = whole; h[0] = 1; return; }
        n = kTaps; base = whole - (kTaps / 2 - 1);
        auto i0 = [](double x) { double s = 1, t = 1; for (int k = 1; k < 24; ++k) { t *= (x * x / 4) / (double)(k * k); s += t; } return s; };
        double sum = 0;
        for (int i = 0; i < kTaps; ++i) {
            const double x = i - (kTaps / 2 - 1) - f, w = x / (kTaps / 2), s = std::sin(M_PI * x) / (M_PI * x);
            h[i] = (float)(s * (std::fabs(w) < 1 ? i0(7.0 * std::sqrt(1 - w * w)) / i0(7.0) : 0)); sum += h[i];
        }
        for (float& v : h) v = (float)(v / sum);
    }
};

struct Delay {
    float buf[2][kLen] = {}; int w = 0, fade = 0; Tap cur, old; double target = 0;
    void reset(double d) { for (auto& b : buf) std::fill(b, b + kLen, 0.0f); w = 0; fade = 0; target = d; cur.set(d); old = cur; }
    void aim(double d) { if (fade == 0 && std::fabs(d - target) > 1e-3) { target = d; old = cur; cur.set(d); fade = kXfade; } }
    float read(const Tap& t, int c) const { float s = 0; for (int i = 0; i < t.n; ++i) s += t.h[i] * buf[c][(w - t.base - i + 2 * kLen) & (kLen - 1)]; return s; }
    void process(float l, float r, float& ol, float& orr) {
        buf[0][w] = l; buf[1][w] = r;
        ol = read(cur, 0); orr = read(cur, 1);
        if (fade > 0) { const float k = (float)fade / kXfade; ol += (read(old, 0) - ol) * k; orr += (read(old, 1) - orr) * k; --fade; }
        w = (w + 1) & (kLen - 1);
    }
};

}  // namespace dry
