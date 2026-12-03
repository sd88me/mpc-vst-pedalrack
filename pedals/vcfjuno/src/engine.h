// VCF-JUNO: the Juno-6 / Juno-106 filter, moved here from Analog Spice (its Juno Filter): four OTA integrators of the IR3109 kind (68k / 68k / 560
// ohm networks, 240 pF + 2.65 pF of pin capacitance) and the Juno-style resonance as a differential-pair OTA that sees the source and the
// filter output (common/src/spice/ota_filter.h, model kJuno). The Juno's chip (A1QH800170) has no published internals, so the resonance
// topology is inferred from the KR-106 emulation's reading of it; MODEL picks the resonance law: Juno-6 k = 0.811 (e^(2.128 r) - 1) soft-clipped
// above 3, Juno-106 a quartic fitted to a hardware sweep with a knee and a self-oscillation boost; and KR-106's peak-pull fit moves the peak
// toward the nominal cutoff. Those constants are from the GPL-3.0 KR-106 emulation. HPF: the Juno-106's switch ahead of the filter.
// Level: 0 dBFS = 1 V into the 68k input (assumed). INPUT is the DRIVE (the small-signal gain stays unity). ENV AMOUNT and the LFO move the
// cutoff in octaves; MODE (not on the original) mixes the stages. QUALITY x2 runs the cells at twice the host rate.
#pragma once

#include "spice/dry_delay.h"
#include "spice/juno_hpf.h"
#include "spice/ota_filter.h"
#include "spice/oversampler2x.h"
#include "spice_engine.h"

#include <algorithm>
#include <cmath>
namespace vj {

struct Controls
{
    float cutoff = 6, resonance = 0, envAmount = 5, lfoRate = 5, lfoDepth = 0, mix = 10; // the panel, 0..10 (ENV 5 = none)
    int model = 0, mode = 0, hpf = 1;                                                     // model 0 = Juno-6, 1 = Juno-106; hpf 0 boost, 1 flat, 2 236 Hz, 3 754 Hz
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
    using Controls = vj::Controls;
    static constexpr int kMaxCh = 2, kFade = 512;
    static constexpr double kVref = 1.0;
    static constexpr double kHzPerAmpJ = 1.0 / (2 * 0.025693) / (2.0 + 68e3 / 560.0) / (2 * M_PI * 242.65e-12);

    void prepare(double rate, const Controls& c)
    {
        ota::Filter::calibrate(ota::kJuno, gcal_[0]);
        for (int k = 0; k < 4; ++k) gcal_[1][k] = gcal_[0][k];
        for (auto& h : hpf_) h.init(rate);
        fs_ = rate;
        envA_ = 1.0 - std::exp(-1.0 / (0.003 * fs_));
        envR_ = 1.0 - std::exp(-1.0 / (0.120 * fs_));
        sm_ = 1.0 - std::exp(-1.0 / (0.004 * fs_));
        active_ = std::clamp(c.model, 0, 1);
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
        if (ch == 0)   // once a frame: the smoothed controls, the LFO, the MODEL change
        {
            const int want = std::clamp(c.model, 0, 1);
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
        hpf_[ch].setPos(std::clamp(c.hpf, 0, 3));
        x = hpf_[ch].run(x);   // the HPF ahead of the VCF
        const double a = std::fabs(x * gi);
        env_[ch] += (a > env_[ch] ? envA_ : envR_) * (a - env_[ch]);
        const double oct = cut_ + envOct(c.envAmount) * std::min(1.0, env_[ch] * 4.0) + lfo_;
        const int mode = std::clamp(c.mode, 0, 4);
        double y = run(ch, active_, x * gi, oct, mode);
        if (fade_ > 0) { const double k = double(fade_) / kFade; y = (1.0 - k) * y + k * run(ch, prev_, x * gi, oct, mode); }
        y /= gi;
        const double ay = std::fabs(y);
        if (ay > 1.5) y = std::copysign(1.5 + 0.5 * std::tanh((ay - 1.5) / 0.5), y);   // safety at self-oscillation
        return dl * (1.0 - mix_) + y * mix_;
    }
    double cutoffNow() const { return std::exp2(cut_ + lfo_); }   // the knob and the LFO (not the follower)

private:
    double dryDelay() const { return os2_ ? 31.8 : 0.0; }
    void snap(const Controls& c)
    {
        cut_ = std::log2(cutoffHz(c.cutoff)); res_ = c.resonance; mix_ = c.mix * 0.1; os2_ = c.quality == 0;
    }
    // KR-106's peak-pull fit (KR106VCF_OPTIMIZED.h, fitted by its author to hardware): the pole frequency scaled by exp(logM(k))
    static double peakPull(double k)
    {
        const double kf = std::min(std::max(k, 0.0), 5.0);
        double logM = 0.20646 + kf * (-0.04140 + kf * (0.00602 - kf * 0.00127));
        if (k < 1.0) logM *= std::max(k, 0.0);
        if (k > 3.7) logM *= std::min(1.0, std::max(0.0, (4.4 - k) / 0.7));
        return logM;
    }
    static double resK(int type, double r)   // resonance law, knob 0..1 -> loop gain (KR-106 ResK_J6 / ResK_J106)
    {
        if (type == 0)
        {
            double k = 0.811 * (std::exp(2.128 * r) - 1.0);
            if (k > 3.0) { const double e = k - 3.0; k = 3.0 + e / (1.0 + e * 0.2); }
            return std::min(k, 6.6);
        }
        const double r2 = r * r, r3 = r2 * r, r4 = r2 * r2;
        double k = 4.6265 * r + 4.3866 * r2 - 8.9869 * r3 + 3.3902 * r4;
        if (r > 0.7) { const double kn = (r - 0.7) / 0.3; k += std::min(kn * kn * 1.2, 0.35); }
        return k * (1.0 + std::max(0.0, (r - 0.898) * (0.17 / 0.102)));
    }
    double run(int ch, int type, double x, double oct, int mode)
    {
        ota::Filter& f = flt_[ch][type];
        f.model = ota::kJuno;
        const double fsS = os2_ ? 2.0 * fs_ : fs_;
        f.T = 1.0 / fsS;
        const double f0 = std::min(std::exp2(oct), 0.45 * fs_);
        const double kres = resK(type, res_ * 0.1), f0c = f0 * std::exp(peakPull(kres));
        const double xwc = std::min(M_PI * f0c / fsS, 1.45), warpc = std::tan(xwc) / xwc;
        f.cutoffParam = f0c / kHzPerAmpJ * warpc;
        f.resParam = kres;
        const double i = x * kVref / 68e3;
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
    JunoHpf hpf_[kMaxCh];
    int active_ = 0, prev_ = 0, fade_ = 0;
};

using Engine = spice::Engine<Unit>;

} // namespace vj
