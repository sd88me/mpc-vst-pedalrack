// DST-1: the 1978 Boss DS-1 (made-in-Japan version) solved from its schematic, moved here from Analog Spice (its Distortion; netlist and checks
// in that repo's netlists/ds1.cir and docs/ds1-model.md): input buffer, transistor booster, op-amp gain stage with the DIST pot, the silicon
// clipping pair, the dual-path tone network, LEVEL and the output follower, as three exactly coupled parts (common/src/spice/ds1_net.h):
// a DK engine up to the op-amp, a linear circuit for the op-amp stage with its output limit after the loop, a DK engine from the op-amp's output.
// Checked against ngspice there: output level within 2.5 %, THD within 0-7 points.
// Level: 0 dBFS in = 0.5 V peak (a hot guitar pickup), 0 dBFS out = 0.25 V peak at the pedal's output.
// QUALITY: x4 / x2 / x1 oversampling. TONE / LEVEL rebuild the output part (cross-faded over 256 samples); DIST rebuilds the op-amp part
// (state kept); both on the engine's worker (common/src/spice_engine.h).
#pragma once

#include "spice/dk_fast.h"
#include "spice/lin_circuit.h"
#include "spice/oversampler2x.h"
#include "spice/ds1_net.h"
#include "spice_engine.h"

namespace dst {

struct Controls
{
    float dist = 5, tone = 5, level = 7;   // the pedal's knobs, 0..10
    float input = 0, output = 0;           // dB
    int effect = 1, quality = 1, mono = 0; // quality 0 x4, 1 x2, 2 x1
};

inline int osOf(int q) { return q <= 0 ? 4 : q == 1 ? 2 : 1; }

class Unit
{
public:
    using Controls = dst::Controls;
    static constexpr int kMaxCh = 2, kFade = 256;
    static constexpr double kVfsIn = 0.5, kVfsOut = 0.25;

    void prepare(double rate, const Controls& c)
    {
        fs_ = rate;
        os_ = osOf(c.quality);
        buildA(a0_, os_);
        buildB(b0_, dist(c), os_);
        buildC(c0_, tone(c), level(c), os_);
        for (int ch = 0; ch < kMaxCh; ++ch) { a_[ch] = a0_.eng; pre_[ch] = a0_.pre; b_[ch] = b0_.eng; c_[ch] = c0_.eng; cOld_[ch] = c0_.eng; }
        ipA_ = a0_.ip; ioC_ = ioCOld_ = c0_.io;
        bOs_ = os_; bDist_ = dist(c); bTone_ = tone(c); bLevel_ = level(c);
        for (auto& o : up_) o.reset();
        for (auto& o : up2_) o.reset();
        fade_ = 0;
        what_ = 0;
    }
    void reset()
    {
        for (int ch = 0; ch < kMaxCh; ++ch) { a_[ch] = a0_.eng; pre_[ch].reset(); b_[ch].reset(); c_[ch] = c0_.eng; }
        for (auto& o : up_) o.reset();
        for (auto& o : up2_) o.reset();
        fade_ = 0;
    }
    bool rebuild(const Controls& c)
    {
        const double d = dist(c), t = tone(c), l = level(c);
        const int o = osOf(c.quality);
        if (o != bOs_)
        {
            buildA(sA_, o); buildB(sB_, d, o); buildC(sC_, t, l, o);
            sOs_ = o; bOs_ = o; bDist_ = d; bTone_ = t; bLevel_ = l; what_ = 1;
            return true;
        }
        int w = 0;
        if (d != bDist_) { buildB(sB_, d, o); bDist_ = d; w |= 2; }
        if (t != bTone_ || l != bLevel_) { buildC(sC_, t, l, o); bTone_ = t; bLevel_ = l; w |= 4; }
        what_ = w;
        return w != 0;
    }
    void adopt()
    {
        if (what_ & 1)
        {
            a0_ = sA_; c0_.eng = sC_.eng; c0_.io = sC_.io;
            for (int ch = 0; ch < kMaxCh; ++ch) { a_[ch] = sA_.eng; pre_[ch] = sA_.pre; b_[ch] = sB_.eng; c_[ch] = sC_.eng; up_[ch].reset(); up2_[ch].reset(); }
            ipA_ = sA_.ip; ioC_ = sC_.io; os_ = sOs_; fade_ = 0;
            return;
        }
        if (what_ & 2)
            for (int ch = 0; ch < kMaxCh; ++ch) { lin::Engine e = sB_.eng; e.adoptState(b_[ch]); b_[ch] = e; }
        if (what_ & 4)
        {
            for (int ch = 0; ch < kMaxCh; ++ch) { cOld_[ch] = c_[ch]; c_[ch] = sC_.eng; }
            ioCOld_ = ioC_; ioC_ = sC_.io; c0_.eng = sC_.eng; c0_.io = sC_.io; fade_ = kFade;
        }
    }
    double sample(int ch, double x, double gi, const Controls&)
    {
        double y = runOs(ch, x * gi * kVfsIn);
        if (ch == 0 && fade_ > 0) --fade_;
        return -y / kVfsOut; // the pedal inverts: polarity kept
    }

private:
    struct A { dk::FastEngineD eng; lin::Engine pre; int ip = 0; };
    struct B { lin::Engine eng; };
    struct C { dk::FastEngineD eng; int io = 0; };

    static double dist(const Controls& c) { return std::round(c.dist * 10.0) / 100.0; }   // 0.01 steps
    static double tone(const Controls& c) { return std::round(c.tone * 4.0) / 40.0; }     // 0.025 steps
    static double level(const Controls& c) { return std::round(c.level * 4.0) / 40.0; }

    double step(int ch, double v)
    {
        a_[ch].process(pre_[ch].process(v));
        const double vp = a_[ch].deviation(ipA_);
        const double vo = ds1::opLimit(b_[ch].process(vp), ds1::Params().vlim);
        c_[ch].process(vo);
        double y = c_[ch].deviation(ioC_);
        if (fade_ > 0)
        {
            cOld_[ch].process(vo);
            const double a = 1.0 - double(fade_) / kFade;
            y = a * y + (1.0 - a) * cOld_[ch].deviation(ioCOld_);
        }
        return y * ds1::kQ3Gain;
    }
    double runOs(int ch, double v)
    {
        if (os_ == 1) return step(ch, v);
        double u0, u1;
        up_[ch].interpolate(v, u0, u1);
        if (os_ == 2) { const double y0 = step(ch, u0), y1 = step(ch, u1); return up_[ch].decimate(y0, y1); }
        double w[4], y[4];
        up2_[ch].interpolate(u0, w[0], w[1]);
        up2_[ch].interpolate(u1, w[2], w[3]);
        for (int k = 0; k < 4; ++k) y[k] = step(ch, w[k]);
        const double d0 = up2_[ch].decimate(y[0], y[1]), d1 = up2_[ch].decimate(y[2], y[3]);
        return up_[ch].decimate(d0, d1);
    }

    void buildA(A& s, int os)
    {
        ds1::Params p;
        dk::Engine e;
        e.init(ds1::stageA2(p), fs_ * os, 9.0);
        s.eng.init(e, 1e-4, true);
        s.eng.setFastV(true);
        s.eng.setVTol(1e-6, 1e-7);
        s.ip = e.index("p");
        s.pre.build(ds1::stageA1(p), fs_ * os, "e1");
    }
    void buildB(B& s, double d, int os)
    {
        ds1::Params p;
        p.dist = d;
        s.eng.build(ds1::stageB(p), fs_ * os, "o");
    }
    void buildC(C& s, double t, double l, int os)
    {
        ds1::Params p;
        p.tone = t;
        p.level = l;
        dk::Engine e;
        e.init(ds1::stageC1(p), fs_ * os, 9.0);
        s.eng.init(e, 1e-4, true);
        s.eng.setFastV(true);
        s.eng.setVTol(1e-6, 1e-7);
        s.io = e.index("b3x");
    }

    double fs_ = 48000;
    int os_ = 2, sOs_ = 2, what_ = 0, fade_ = 0;
    A a0_, sA_;
    B b0_, sB_;
    C c0_, sC_;
    dk::FastEngineD a_[kMaxCh], c_[kMaxCh], cOld_[kMaxCh];
    lin::Engine b_[kMaxCh], pre_[kMaxCh];
    int ipA_ = 0, ioC_ = 0, ioCOld_ = 0;
    dk::Oversampler2x up_[kMaxCh], up2_[kMaxCh];
    // the worker's: what the slots hold
    int bOs_ = 0;
    double bDist_ = -1, bTone_ = -1, bLevel_ = -1;
};

using Engine = spice::Engine<Unit>;

} // namespace dst
