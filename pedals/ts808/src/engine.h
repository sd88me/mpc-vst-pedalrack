// TS808: the 1979 Ibanez TS808 Tube Screamer, moved here from Analog Spice (its Overdrive; docs/ts808-model.md there), solved from a hobbyist
// trace of a unit (S. Cerutti; not a maker's drawing): input follower, JRC4558 stage with the DRIVE pot and a silicon diode pair in its feedback
// loop (lin::NLEngine: two diode ports, closed-form Newton), the 1K / 0.22u low-pass, the TONE stage, LEVEL and the output follower
// (common/src/spice/ts808_net.h). Within 0.1 dB of ngspice there.
// Level: 0 dBFS in = 0.5 V peak (a hot pickup), 0 dBFS out = 1 V peak at the pedal's output. DRIVE is a 500K audio-taper pot, TONE 20K,
// LEVEL 100K linear. QUALITY: x4 / x2 / x1 oversampling. DRIVE rebuilds the loop (state kept); TONE / LEVEL rebuild the output stage; on the
// engine's worker (common/src/spice_engine.h).
#pragma once

#include "spice/oversampler2x.h"
#include "spice/ts808_net.h"
#include "spice_engine.h"

namespace ts {

struct Controls
{
    float drive = 5, tone = 5, level = 5;  // the pedal's knobs, 0..10
    float input = 0, output = 0;           // dB
    int effect = 1, quality = 1, mono = 0; // quality 0 x4, 1 x2, 2 x1
};

inline int osOf(int q) { return q <= 0 ? 4 : q == 1 ? 2 : 1; }

class Unit
{
public:
    using Controls = ts::Controls;
    static constexpr int kMaxCh = 2;
    static constexpr double kVfsIn = 0.5, kVfsOut = 1.0;

    void prepare(double rate, const Controls& c)
    {
        fs_ = rate;
        os_ = osOf(c.quality);
        for (auto& ch : ch_) build(ch, drive(c), tone(c), level(c), os_);
        bOs_ = os_; bD_ = drive(c); bT_ = tone(c); bL_ = level(c);
        for (auto& o : up_) o.reset();
        for (auto& o : up2_) o.reset();
        what_ = 0;
    }
    void reset()
    {
        for (auto& ch : ch_) { ch.a.reset(); ch.b.reset(); }
        for (auto& o : up_) o.reset();
        for (auto& o : up2_) o.reset();
    }
    bool rebuild(const Controls& c)
    {
        const double d = drive(c), t = tone(c), l = level(c);
        const int o = osOf(c.quality);
        if (o != bOs_)
        {
            for (auto& ch : sR_) build(ch, d, t, l, o);
            sOs_ = o; bOs_ = o; bD_ = d; bT_ = t; bL_ = l; what_ = 1;
            return true;
        }
        int w = 0;
        ts808::Params p;
        p.drive = d; p.tone = t; p.level = l;
        if (d != bD_)
        {
            for (auto& e : sA_) { e.build(ts808::stageA(p), fs_ * o, ts808::portsA(p), {"o"}); e.setTol(1e-6); }
            bD_ = d; w |= 2;
        }
        if (t != bT_ || l != bL_) { sB_.build(ts808::stageB(p), fs_ * o, "out"); bT_ = t; bL_ = l; w |= 4; }
        what_ = w;
        return w != 0;
    }
    void adopt()
    {
        if (what_ & 1)
        {
            for (int c = 0; c < kMaxCh; ++c) { ch_[c] = sR_[c]; up_[c].reset(); up2_[c].reset(); }
            os_ = sOs_;
            return;
        }
        if (what_ & 2)
            for (int c = 0; c < kMaxCh; ++c) { sA_[c].adoptState(ch_[c].a); ch_[c].a = sA_[c]; }
        if (what_ & 4)
            for (int c = 0; c < kMaxCh; ++c) { lin::Engine e = sB_; e.adoptState(ch_[c].b); ch_[c].b = e; }
    }
    double sample(int ch, double x, double gi, const Controls&) { return runOs(ch, x * gi * kVfsIn) / kVfsOut; }

private:
    struct Chan { lin::NLEngine a; lin::Engine b; };
    static double drive(const Controls& c) { return std::round(c.drive * 10.0) / 100.0; }   // 0.01 steps
    static double tone(const Controls& c) { return std::round(c.tone * 4.0) / 40.0; }       // 0.025 steps
    static double level(const Controls& c) { return std::round(c.level * 4.0) / 40.0; }

    void build(Chan& c, double d, double t, double l, int os)
    {
        ts808::Params p;
        p.drive = d; p.tone = t; p.level = l;
        c.a.build(ts808::stageA(p), fs_ * os, ts808::portsA(p), {"o"});
        c.a.setTol(1e-6);
        c.b.build(ts808::stageB(p), fs_ * os, "out");
    }
    double step(int c, double v) { const double u[1] = {v}; ch_[c].a.process(u); return ch_[c].b.process(ch_[c].a.out(0)); }
    double runOs(int c, double v)
    {
        if (os_ == 1) return step(c, v);
        double u0, u1;
        up_[c].interpolate(v, u0, u1);
        if (os_ == 2) { const double y0 = step(c, u0), y1 = step(c, u1); return up_[c].decimate(y0, y1); }
        double w[4], y[4];
        up2_[c].interpolate(u0, w[0], w[1]);
        up2_[c].interpolate(u1, w[2], w[3]);
        for (int k = 0; k < 4; ++k) y[k] = step(c, w[k]);
        const double d0 = up2_[c].decimate(y[0], y[1]), d1 = up2_[c].decimate(y[2], y[3]);
        return up_[c].decimate(d0, d1);
    }

    double fs_ = 48000;
    int os_ = 2, sOs_ = 2, what_ = 0;
    Chan ch_[kMaxCh], sR_[kMaxCh];
    lin::NLEngine sA_[kMaxCh];
    lin::Engine sB_;
    dk::Oversampler2x up_[kMaxCh], up2_[kMaxCh];
    int bOs_ = 0;
    double bD_ = -1, bT_ = -1, bL_ = -1;
};

using Engine = spice::Engine<Unit>;

} // namespace ts
