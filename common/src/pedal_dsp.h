// The series' shared circuit parts (first written for BBD-104, pedals/bbd104/src/engine.h, which keeps its own copy):
// the curves of the op amps and OTAs, pot tapers, first-order and Sallen-Key sections in the trapezoidal form the DK solver
// uses, the op amp DRIVE stage as a netlist with Newton on its output stage (Lemus' method, lemus/dk.h), hiss, 2x
// oversampling, and the host's tempo. Volts throughout; 0 dBFS at the plugin's jacks is kVolts peak.
#pragma once

#include "lemus/dk.h"
#include "lemus/oversampler.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace pedal {

constexpr double kVolts = 1.0; // 0 dBFS = 1 V peak at the jacks (instrument / line level)
constexpr double kVt = 0.02585; // thermal voltage at 300 K
constexpr double k2Vt = 2 * kVt; // a differential pair's tanh knee

struct HostTime
{
    bool valid = false, playing = false;
    double bpm = 120.0, ppq = 0.0;
};

// Musical divisions for SYNC, in quarter notes (BBD-104's).
static const char* const kDivNames[] = {"1/32", "1/16T", "1/16", "1/8T", "1/16D", "1/8", "1/4T", "1/8D", "1/4", "1/2T", "1/4D", "1/2", "1/1", "2/1", "4/1"};
static const double kDivBeats[] = {0.125, 1.0 / 6, 0.25, 1.0 / 3, 0.375, 0.5, 2.0 / 3, 0.75, 1.0, 4.0 / 3, 1.5, 2.0, 4.0, 8.0, 16.0};
constexpr int kDivs = (int)(sizeof kDivBeats / sizeof kDivBeats[0]);

template <class T> inline T clamp(T v, T lo, T hi) { return std::min(std::max(v, lo), hi); }

// A log (audio-taper) pot: (b^x - 1) / (b - 1), "mid" at half rotation.
inline double audioTaper(double x, double mid = 0.15)
{
    const double b = ((1 - mid) / mid) * ((1 - mid) / mid);
    return (std::pow(b, x) - 1) / (b - 1);
}

// tanh to about 2e-6 (a rational fit, clamped where it reaches 1).
inline double ftanh(double x)
{
    if (x > 4.97) return 1.0;
    if (x < -4.97) return -1.0;
    const double x2 = x * x;
    return x * (135135 + x2 * (17325 + x2 * (378 + x2))) / (135135 + x2 * (62370 + x2 * (3150 + 28 * x2)));
}
// Soft rail limiting: linear up to lim - knee, then rounding into lim.
inline double rail(double v, double lim, double knee = 1.0)
{
    const double a = std::fabs(v), s = lim - knee;
    if (a <= s) return v;
    return std::copysign(s + knee * std::tanh((a - s) / knee), v);
}
// An op amp's output stage: linear to 85 % of its swing, then rounding into it (value and slope).
inline double knee(double x, double& slope)
{
    const double a = std::fabs(x), k = 0.85;
    if (a <= k) { slope = 1; return x; }
    const double t = ftanh((a - k) / (1 - k));
    slope = 1 - t * t;
    return std::copysign(k + (1 - k) * t, x);
}
// An OTA (LM13700 / CA3080) fed through an input divider: its output follows tanh of the differential input over 2 Vt.
// v: the voltage before the divider; div: the divider's ratio; g: the gain at small signals (output per input volt).
inline double ota(double v, double div, double g) { return g / div * k2Vt * ftanh(v * div / k2Vt); }

// First-order sections, trapezoidal (bilinear) like the DK solver. a() and b() give the output as a*x + b for the
// coming sample, for a loop solved implicitly (Newton) around them; process() commits the sample.
struct OnePoleLP
{
    double a0 = 1, s = 0; // y = a0 x + s
    double k = 0;
    void set(double hz, double fs)
    {
        const double w = std::tan(M_PI * std::min(hz, 0.49 * fs) / fs);
        k = w / (1 + w);
        a0 = k;
    }
    double a() const { return a0; }
    double b() const { return (1 - a0) * s; }
    double process(double x)
    {
        const double v = (x - s) * k, y = v + s;
        s = y + v;
        return y;
    }
    void reset(double v = 0) { s = v; }
};
struct OnePoleHP
{
    OnePoleLP lp;
    void set(double hz, double fs) { lp.set(hz, fs); }
    double a() const { return 1 - lp.a(); }
    double b() const { return -lp.b(); }
    double process(double x) { return x - lp.process(x); }
    void reset() { lp.reset(); }
};

// A cascade of second-order sections (transposed direct form II).
struct Biquads
{
    static constexpr int N = 4;
    int n = 0;
    double b0[N]{}, b1[N]{}, b2[N]{}, a1[N]{}, a2[N]{}, z1[N]{}, z2[N]{};

    void reset() { std::memset(z1, 0, sizeof z1); std::memset(z2, 0, sizeof z2); }
    double run(double x)
    {
        for (int k = 0; k < n; ++k)
        {
            const double y = b0[k] * x + z1[k];
            z1[k] = b1[k] * x - a1[k] * y + z2[k];
            z2[k] = b2[k] * x - a2[k] * y;
            x = y;
        }
        return x;
    }
};

// Unity-gain Sallen-Key low-pass sections: {series R, second R, feedback C, ground C}; transfer function
// 1 / (s^2 R1 R2 Cf Cg + s Cg (R1 + R2) + 1) through the trapezoidal rule.
struct SK { double r1, r2, cf, cg; };
inline bool compileSallenKey(const SK* s, int n, double T, Biquads& out)
{
    if (n > Biquads::N) return false;
    const double K = 2.0 / T;
    out.n = n;
    for (int k = 0; k < n; ++k)
    {
        const double A = s[k].r1 * s[k].r2 * s[k].cf * s[k].cg, B = s[k].cg * (s[k].r1 + s[k].r2);
        const double a0 = A * K * K + B * K + 1.0;
        out.b0[k] = out.b2[k] = 1.0 / a0;
        out.b1[k] = 2.0 / a0;
        out.a1[k] = (2.0 - 2.0 * A * K * K) / a0;
        out.a2[k] = (A * K * K - B * K + 1.0) / a0;
    }
    out.reset();
    return true;
}

// A non-inverting op amp DRIVE stage (the input buffer of every pedal in the series): input network cIn - rIn - (rBias ||
// cShunt), gain 1 + P / (rGain + 1/s cGain) with P the DRIVE pot (a rheostat, audio or linear taper). The op amp: a
// transconductance gm (open-loop gain gm Ro = 2e5) into a 50 ohm output, its current limited so that the output saturates
// round `swing` volts: the one nonlinear port, solved by Newton every sample (1 sensed voltage, 1 current).
struct DriveParts
{
    double cIn, rIn, rBias, cShunt; // input network
    double pot;                     // DRIVE pot (ohms, full rotation)
    double rGain, cGain;            // to ground from the inverting input (cGain 0: a plain resistor)
    double swing;                   // output swing (volts)
    bool audio;                     // audio-taper pot
};

class DriveStage
{
public:
    void build(const DriveParts& p, double T)
    {
        p_ = p;
        net_ = rat::Netlist();
        net_.source("in", "0");
        net_.capacitor("in", "a", p.cIn);
        net_.resistor("a", "p", p.rIn);
        net_.resistor("p", "0", p.rBias);
        net_.capacitor("p", "0", p.cShunt);
        pot_ = net_.resistor("o", "n", 20.0);
        if (p.cGain > 0)
        {
            net_.resistor("n", "m", p.rGain);
            net_.capacitor("m", "0", p.cGain);
        }
        else
            net_.resistor("n", "0", p.rGain);
        net_.resistor("o", "0", kRo);
        net_.sense("p", "n");
        net_.inject("o", "0");
        net_.output("o", "0");
        T_ = T;
        imax_ = p.swing / kRo;
        knob_ = -1;
        setDrive(0.0);
    }
    void setDrive(double knob) // 0..10
    {
        if (knob == knob_) return;
        knob_ = knob;
        const double x = clamp(knob / 10.0, 0.0, 1.0);
        net_.setResistance(pot_, 20.0 + p_.pot * (p_.audio ? audioTaper(x) : x));
        c_.compile(net_, T_, m_);
    }
    double gain() const { return 1 + (net_.resistance(pot_)) / p_.rGain; } // mid-band
    struct State { double z[4] = {0, 0, 0, 0}, v = 0; };
    double run(State& s, double u) const
    {
        const auto& m = m_;
        double p = m.E[0][0] * u;
        for (int k = 0; k < m.nz; ++k) p += m.D[0][k] * s.z[k];
        const double F = m.F[0][0];
        // inside the output stage's linear region the linear solution is the answer; past it, Newton from the last one
        const double lin = p / (1 - F * kGm);
        double v = std::fabs(kGm * lin) < 0.85 * imax_ ? lin : s.v, i = 0;
        for (int it = 0; it < 40; ++it)
        {
            double slope;
            i = imax_ * knee(kGm * v / imax_, slope);
            const double di = kGm * slope, r = v - p - F * i;
            double dv = r / (F * di - 1);
            dv = clamp(dv, -0.5, 0.5);
            if (std::fabs(dv) * kGm * kRo < 1e-6) { i += di * dv; v += dv; break; }
            v += dv;
        }
        s.v = v;
        double y = m.Eo[0][0] * u + m.Fo[0][0] * i, zn[4];
        for (int k = 0; k < m.nz; ++k) y += m.Do[0][k] * s.z[k];
        for (int r = 0; r < m.nz; ++r)
        {
            double a = m.B[r][0] * u + m.C[r][0] * i;
            for (int k = 0; k < m.nz; ++k) a += m.A[r][k] * s.z[k];
            zn[r] = a;
        }
        std::memcpy(s.z, zn, sizeof(double) * (size_t)m.nz);
        return y;
    }

private:
    static constexpr double kRo = 50.0, kGm = 2e5 / kRo;
    DriveParts p_{};
    rat::Netlist net_;
    rat::DKCompiler c_;
    rat::DKMatrices m_;
    int pot_ = 0;
    double T_ = 1.0 / 96000, imax_ = 0.1, knob_ = -1;
};

// Hiss: white, about unit variance (a sum of uniforms), from a xorshift generator. Never on a lock or the heap.
struct Noise
{
    uint32_t s = 0x9e3779b9u;
    double uniform() // -1 .. 1
    {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return (double)s * (2.0 / 4294967296.0) - 1.0;
    }
    double gauss() { return (uniform() + uniform() + uniform()) * 1.0; } // variance 1
};

// A control that glides to its target (one pole, `ms` to about 63 %), so knob moves do not zipper.
struct Glide
{
    double v = 0, k = 1;
    void set(double ms, double fs) { k = 1 - std::exp(-1.0 / (std::max(ms, 0.01) * 1e-3 * fs)); }
    double run(double target) { return v += (target - v) * k; }
    void jump(double target) { v = target; }
};

} // namespace pedal
