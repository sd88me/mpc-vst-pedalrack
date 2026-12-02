// RODENT-308: the ProCo RAT (1984 "White Face" small box, LM308) as Lemus models it (github.com/lemus-dev/lemus,
// machines/rat): the whole circuit, input network to VOLUME, as one nodal DK system solved with Newton at the oversampled
// rate (src/rat/, vendored unchanged but for the chosen oversampling). This file is only the plugin's side of it:
//
//  in -> INPUT trim -> 0 dBFS = +4 dBu (1.74 V peak) -> x8 / x4 / x2 (QUALITY) -> the RAT (Captured calibration: the
//     LM308 trims fitted to real pedals) -> down -> OUTPUT trim -> out
//  BYPASS: true bypass with a 5 ms crossfade (the real switch clicks); bypassed, the circuit rests and the output is the input,
//     bit for bit. OUTPUT trims the pedal only (true bypass is untouched).
//
// CPU: the circuit is costly (x86: 9 % of a core a channel at x8), so: QUALITY; a side whose input is the other's (the MPC's
// mono sources) is not computed twice (Lemus's lockstep: the right channel takes a copy of the left's state when they first
// differ); MONO runs L+R through one circuit; a channel sleeps after 100 ms of silent input once its output is quiet.
#pragma once

#include "rat/unit.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace rodent {

// The front end's values, in panel units.
struct Controls
{
    float distortion = 5, filter = 4, volume = 5; // the pedal's knobs, 0..10
    float input = 0, output = 0;                  // dB
    int effect = 1;                               // 1 on, 0 bypassed
    int quality = 1;                              // 0 x8, 1 x4, 2 x2
    int mono = 0;                                 // 1: L+R through one circuit
};

inline int qualityFactor(int q) { return q <= 0 ? 8 : q == 1 ? 4 : 2; }

class Engine
{
public:
    Controls c;

    Engine()
    {
        for (auto& ch : ch_)
        {
            ch.pedal().setCalibration(rat::capturedCalibration()); // builds the circuit (allocates: here only)
            ch.setEngaged(true);                                   // the bypass is ours (below)
        }
    }

    // The host's rate or QUALITY changed: rebuild both sides at the new rate (no allocation; the circuit settles to its
    // operating point, a few ms of work).
    void prepare(double hostRate)
    {
        rate_ = hostRate;
        factor_ = qualityFactor(c.quality);
        apply(true);
        for (auto& ch : ch_)
            ch.prepare(hostRate, factor_);
        lockstep_ = true;
        for (auto& i : idle_) i = Idle{};
        fade_ = c.effect ? 1.0 : 0.0;
        fadeStep_ = 1.0 / std::max(1.0, 0.005 * hostRate);
        quietLimit_ = (int)(0.1 * hostRate);
    }

    // A preset or a state load: the knobs jump instead of gliding.
    void settle()
    {
        apply(true);
        fade_ = c.effect ? 1.0 : 0.0;
    }

    void process(const float* inL, const float* inR, float* outL, float* outR, int n)
    {
        if (qualityFactor(c.quality) != factor_ && rate_ > 0)
            prepare(rate_);
        apply(false);
        const double outGain = std::pow(10.0, c.output / 20.0);
        const double target = c.effect ? 1.0 : 0.0;

        // bypassed and faded out: the input, bit for bit, and the circuit rests
        if (fade_ == 0.0 && target == 0.0)
        {
            if (outL != inL) std::memcpy(outL, inL, sizeof(float) * n);
            if (outR != inR) std::memcpy(outR, inR, sizeof(float) * n);
            return;
        }

        // which sides need a circuit: MONO or identical sides -> the left one does the work for both
        bool one = c.mono != 0;
        if (!one && lockstep_)
        {
            if (std::memcmp(inL, inR, sizeof(float) * n) == 0)
                one = true;
            else
            {
                ch_[1].copyStateFrom(ch_[0]);
                idle_[1] = idle_[0];
                lockstep_ = false;
            }
        }
        if (c.mono) lockstep_ = true; // back to STEREO: the right side starts from the left's state

        for (int i = 0; i < n; ++i)
        {
            const double xl = inL[i], xr = inR[i];
            double yl, yr;
            if (one)
            {
                const double x = c.mono ? 0.5 * (xl + xr) : xl;
                yl = yr = run(0, x);
            }
            else if (!idle_[0].asleep && !idle_[1].asleep)
                rat::Channel::processPair(ch_[0], ch_[1], xl, xr, yl, yr);
            else
            {
                yl = run(0, xl);
                yr = run(1, xr);
            }
            if (fade_ != target)
                fade_ = target > fade_ ? std::min(target, fade_ + fadeStep_) : std::max(target, fade_ - fadeStep_);
            const double w = fade_ * outGain;
            outL[i] = (float)(w * yl + (1 - fade_) * xl);
            outR[i] = (float)(w * yr + (1 - fade_) * xr);
        }
        // sleep bookkeeping, a block at a time
        for (int s = 0; s < (one ? 1 : 2); ++s)
            track(s, s ? inR : inL, s ? outR : outL, n, one && c.mono ? inR : nullptr);
        if (one) idle_[1] = idle_[0];
    }

    int factor() const { return factor_; }
    const rat::Channel& channel(int s) const { return ch_[s]; }
    bool asleep(int s) const { return idle_[s].asleep; }

private:
    struct Idle
    {
        int quiet = 0; // samples of silent input in a row
        bool asleep = false;
    };

    double run(int s, double x)
    {
        Idle& d = idle_[s];
        if (d.asleep)
        {
            if (x == 0.0) return 0.0;
            d.asleep = false;
        }
        return ch_[s].process(x);
    }

    // Asleep after 100 ms of input under -200 dBFS with the output under -120 dB (at full DISTORTION the pedal has about
    // 70 dB of gain, so anything louder can still be heard). The state stays where it was: it is the operating point.
    void track(int s, const float* in, const float* out, int n, const float* in2)
    {
        Idle& d = idle_[s];
        if (d.asleep) return;
        float pin = 0, pout = 0;
        for (int i = 0; i < n; ++i)
        {
            pin = std::max(pin, std::fabs(in[i]));
            if (in2) pin = std::max(pin, std::fabs(in2[i]));
            pout = std::max(pout, std::fabs(out[i]));
        }
        if (pin > 1e-10f || pout > 1e-6f || fade_ < 1.0)
        {
            d.quiet = 0;
            return;
        }
        d.quiet += n;
        if (d.quiet >= quietLimit_) d.asleep = true;
    }

    void apply(bool immediate)
    {
        rat::Controls k;
        k.distortion = std::clamp(c.distortion / 10.0, 0.0, 1.0);
        k.filter = std::clamp(c.filter / 10.0, 0.0, 1.0);
        k.volume = std::clamp(c.volume / 10.0, 0.0, 1.0);
        for (auto& ch : ch_)
        {
            ch.pedal().setControls(k, immediate);
            ch.setInputGainDb(c.input);
        }
    }

    rat::Channel ch_[2];
    Idle idle_[2];
    double rate_ = 0, fade_ = 1, fadeStep_ = 1.0 / 240;
    int factor_ = 4, quietLimit_ = 4800;
    bool lockstep_ = true;
};

} // namespace rodent
