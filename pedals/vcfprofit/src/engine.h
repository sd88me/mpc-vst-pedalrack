// VCF-PROFIT: the Prophet-5's two four-pole filters (rev 1/2 SSM 2040, rev 3 CEM 3320), moved here from Analog Spice (its Four Pole Filter), solved
// per sample from their circuits (common/src/spice/ota_filter.h, transcribed from the Profit-5 port's netlists and checked against ngspice there):
//   REV 1/2: four cells I = -Iabc tanh(u / 2Vt) with unity buffers, 10k / 10k / 200 ohm networks, the high-passed feedback through a current-output VCA.
//   REV 3:   four current-in, current-out cells -a Iref tanh(i / Iref) with 100k / 91k networks, the feedback through the Q network and VCA.
// CUTOFF is the cells' pole frequency (where the resonance peaks). RESONANCE 0..10 is the instrument's RES scale: both self-oscillate near the top.
// Level: 0 dBFS = 0.5 V at the input network (assumed). INPUT is the DRIVE: the small-signal gain at zero resonance stays unity (scaled back).
// ENV AMOUNT moves the cutoff with the input's level (3 ms / 120 ms follower), the LFO is a sine on it. MODE (not on the original): the
// four stages' pole mixes, LP 24 being the original. QUALITY x2 runs the cells at twice the host rate (the dry path delayed to match for MIX).
#pragma once

#include "spice/dry_delay.h"
#include "spice/ota_filter.h"
#include "spice/oversampler2x.h"
#include "spice_engine.h"

#include <algorithm>
#include <cmath>

namespace vp {

struct Controls
{
    float cutoff = 6, resonance = 0, envAmount = 5, lfoRate = 5, lfoDepth = 0, mix = 10; // the panel, 0..10 (ENV 5 = none)
    int rev = 0, mode = 0;                                                                // rev 0 = REV 1/2, 1 = REV 3
    float input = 0, output = 0;
    int effect = 1, quality = 0, mono = 0; // quality 0 x2, 1 x1
};

inline double cutoffHz(double k) { return 20.0 * std::pow(1000.0, k / 10.0); }   // 20 Hz .. 20 kHz
inline double lfoHz(double k) { return 0.05 * std::pow(400.0, k / 10.0); }       // 0.05 .. 20 Hz
inline double envOct(double k) { return (k - 5.0) * 0.8; }                        // -4 .. +4 octaves
inline double depthOct(double k) { return k * 0.4; }                              // 0 .. 4 octaves

class Unit
{
public:
    using Controls = vp::Controls;
    static constexpr int kMaxCh = 2, kFade = 512;
    static constexpr double kVref = 0.5;
    static constexpr double kHzPerAmpA = 1.0 / (2 * 0.025693) / 52.0 / (2 * M_PI * 1e-9);

    void prepare(double rate, const Controls& c)
    {
        ota::Filter::calibrate(ota::kSsm2040, gcal_[0]);
        ota::Filter::calibrate(ota::kCem3320, gcal_[1]);
        fs_ = rate;
        envA_ = 1.0 - std::exp(-1.0 / (0.003 * fs_));
        envR_ = 1.0 - std::exp(-1.0 / (0.120 * fs_));
        sm_ = 1.0 - std::exp(-1.0 / (0.004 * fs_));
        active_ = std::clamp(c.rev, 0, 1);
        snap(c);
        reset();
    }
    void reset()
    {
        for (int ch = 0; ch < kMaxCh; ++ch)
        {
            for (auto& f : flt_[ch]) { f.reset(); f.vPrev_[0] = f.vPrev_[1] = f.vPrev_[2] = f.vPrev_[3] = 0; }
            os_[ch][0].reset(); os_[ch][1].reset();
            env_[ch] = 0;
            dry_[ch].reset(dryDelay());
        }
        lfoPh_ = 0;
        fade_ = 0;
    }
    bool rebuild(const Controls&) { return false; }
    void adopt() {}
    double sample(int ch, double x, double gi, const Controls& c)
    {
        if (ch == 0)   // once a frame: the smoothed controls, the LFO, the REV change
        {
            const int want = std::clamp(c.rev, 0, 1);
            if (want != active_)
            {
                prev_ = active_; active_ = want; fade_ = kFade;
                for (int k = 0; k < kMaxCh; ++k) { flt_[k][active_].reset(); os_[k][active_].reset(); }
            }
            else if (fade_ > 0)
                --fade_;
            cut_ += sm_ * (std::log2(cutoffHz(c.cutoff)) - cut_);
            res_ += sm_ * (c.resonance - res_);
            mix_ += sm_ * (c.mix * 0.1 - mix_);
            lfo_ = depthOct(c.lfoDepth) * std::sin(lfoPh_);
            lfoPh_ += 2 * M_PI * lfoHz(c.lfoRate) / fs_;
            if (lfoPh_ > 2 * M_PI) lfoPh_ -= 2 * M_PI;
            os2_ = c.quality == 0;
            for (int k = 0; k < kMaxCh; ++k) dry_[k].aim(dryDelay());
        }
        float dl, dz;
        dry_[ch].process(float(x), 0.0f, dl, dz);
        const double a = std::fabs(x * gi);
        env_[ch] += (a > env_[ch] ? envA_ : envR_) * (a - env_[ch]);
        const double oct = cut_ + envOct(c.envAmount) * std::min(1.0, env_[ch] * 4.0) + lfo_;
        const int mode = std::clamp(c.mode, 0, 4);
        double y = run(ch, active_, x * gi, oct, mode);
        if (fade_ > 0) { const double k = double(fade_) / kFade; y = (1.0 - k) * y + k * run(ch, prev_, x * gi, oct, mode); }
        y /= gi;
        const double ay = std::fabs(y);
        if (ay > 1.5) y = std::copysign(1.5 + 0.5 * std::tanh((ay - 1.5) / 0.5), y);   // REV 3's self-oscillation is far above full scale
        return dl * (1.0 - mix_) + y * mix_;
    }
    double cutoffNow() const { return std::exp2(cut_ + lfo_); }   // the knob and the LFO (not the follower)

private:
    double dryDelay() const { return os2_ ? 31.8 : 0.0; }
    void snap(const Controls& c)
    {
        cut_ = std::log2(cutoffHz(c.cutoff)); res_ = c.resonance; mix_ = c.mix * 0.1; os2_ = c.quality == 0;
    }
    double run(int ch, int type, double x, double oct, int mode)
    {
        ota::Filter& f = flt_[ch][type];
        f.model = type == 0 ? ota::kSsm2040 : ota::kCem3320;
        const double fsS = os2_ ? 2.0 * fs_ : fs_;
        f.T = 1.0 / fsS;
        const double f0 = std::min(std::exp2(oct), 0.45 * fs_);
        const double xw = std::min(M_PI * f0 / fsS, 1.45), warp = std::tan(xw) / xw;
        if (type == 0) { f.cutoffParam = f0 / kHzPerAmpA * warp; f.resParam = std::max(0.0, res_ - 0.65) / 30e3; }
        else { f.cutoffParam = 0.0857 * (f0 / 1000.0) * warp; f.resParam = res_ / 200e3; }
        const double rin = type == 0 ? 10e3 : 91e3, i = x * kVref / rin;
        double out;
        if (!os2_) { f.process(i); out = f.mixOut(mode, gcal_[type]); }
        else
        {
            double a, b;
            os_[ch][type].interpolate(i, a, b);
            f.process(a);
            const double ya = f.mixOut(mode, gcal_[type]);
            f.process(b);
            const double yb = f.mixOut(mode, gcal_[type]);
            out = os_[ch][type].decimate(ya, yb);
        }
        return out / kVref;
    }

    double fs_ = 48000, envA_ = 0.01, envR_ = 0.0002, sm_ = 0.005, lfoPh_ = 0, lfo_ = 0;
    double cut_ = 10, res_ = 0, mix_ = 1;
    bool os2_ = true;
    double gcal_[2][4] = {{1, 1, 1, 1}, {1, 1, 1, 1}};
    ota::Filter flt_[kMaxCh][2];
    dk::Oversampler2x os_[kMaxCh][2];
    double env_[kMaxCh] = {0, 0};
    dry::Delay dry_[kMaxCh];
    int active_ = 0, prev_ = 0, fade_ = 0;
};

using Engine = spice::Engine<Unit>;

} // namespace vp
