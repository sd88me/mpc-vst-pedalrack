// The Juno-106's high-pass filter ahead of the VCF: a 4-position switch (bottom to top): 0 bass boost, 1 flat, 2 HPF 236 Hz, 3 HPF 754 Hz.
// Values from the KR-106 emulation (~/mpc-vst-jn106/src/dsp/KR106_HPF.h, GPL-3.0, its author's circuit analysis and ngspice simulation):
//   positions 2 / 3: first order, C = .015 uF / .0047 uF into R_eff = 1M || 47K = 44.9K -> 236 Hz / 754 Hz;
//   position 0: the bass-boost network (R1 47K, C1 .047 uF, CA .01 uF, Rg 10K, Rf 100K, Cf .022 uF, R43 47K, R44 220K, R45 47K) as H(s) = N / D,
//   bilinear (its poles and zeros sit at 60-200 Hz), +9.4 dB shelf; verified by the KR-106 author against a Juno-106 noise sweep (0.55 dB rms).
// A switch change cross-fades over 64 samples, as the KR-106 does.
#pragma once
#include <cmath>
#include <algorithm>

struct JunoHpf {
    struct Boost {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        void init(double fs) {
            const double R1 = 47e3, C1 = 0.047e-6, CA = 0.01e-6, Rg = 10e3, Rf = 100e3, Cf = 0.022e-6, R43 = 47e3, R44 = 220e3, R45 = 47e3;
            const double t1z = R1 * C1, t1p = R1 * (C1 + CA), t2z = (Rg * Rf / (Rg + Rf)) * Cf, t2p = Rf * Cf;
            const double ag = (R45 / R44) * (1 + Rf / Rg), dir = R45 / R43;
            const double D0 = 1, D1 = t1p + t2p, D2 = t1p * t2p, N0 = dir * D0 + ag, N1 = dir * D1 + ag * (t1z + t2z), N2 = dir * D2 + ag * t1z * t2z;
            const double K = 2 * fs, K2 = K * K, a0 = D0 + D1 * K + D2 * K2;
            b0 = (N0 + N1 * K + N2 * K2) / a0; b1 = 2 * (N0 - N2 * K2) / a0; b2 = (N0 - N1 * K + N2 * K2) / a0;
            a1 = 2 * (D0 - D2 * K2) / a0; a2 = (D0 - D1 * K + D2 * K2) / a0; z1 = z2 = 0;
        }
        double run(double x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    };
    struct Hp1 {   // first-order high-pass, trapezoidal (TPT)
        double g = 0, s = 0;
        void set(double fc, double fs) { g = std::tan(M_PI * fc / fs); }
        double run(double x) { const double v = (x - s) * g / (1 + g); const double lp = v + s; s = lp + v; return x - lp; }
    };
    double fs = 48000; int pos = 1, prev = 1, fade = 0;
    Boost boost; Hp1 hp236, hp754;
    void init(double sampleRate) { fs = sampleRate; boost.init(fs); hp236.set(236.0, fs); hp754.set(754.0, fs); hp236.s = hp754.s = 0; fade = 0; }
    void setPos(int p) { p = std::min(3, std::max(0, p)); if (p != pos) { prev = pos; pos = p; fade = 64; } }
    double runPos(int p, double x) { return p == 0 ? boost.run(x) : p == 2 ? hp236.run(x) : p == 3 ? hp754.run(x) : x; }
    double run(double x) {
        // every branch runs every sample so that a switch change finds it settled
        const double y0 = boost.run(x), y2 = hp236.run(x), y3 = hp754.run(x);
        auto pick = [&](int p) { return p == 0 ? y0 : p == 2 ? y2 : p == 3 ? y3 : x; };
        double y = pick(pos);
        if (fade > 0) { const double k = fade / 64.0; y = (1 - k) * y + k * pick(prev); --fade; }
        return y;
    }
};
