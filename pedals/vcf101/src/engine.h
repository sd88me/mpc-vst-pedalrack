// VCF-101: the SH-101's four-pole OTA filter, moved here from Analog Spice (its Mono Filter): the IR3109 with its 68k / 68k / 560 networks, 240 pF
// capacitors, buffers and the resonance loop through TR26 / TR27 and the D30 / D31 clamp, solved by Lemus's Ir3109Vcf (common/src/spice/ir3109/,
// AGPL-3.0; see vcf_ir3109.h for what it models and its sources). This file feeds it: the input as a source into stage 1 through 68k (unity),
// CUTOFF as the OTAs' bias current (from a table of the stages' pole frequency), RESONANCE as VR18's travel; 20 uV of circuit noise starts the
// self-oscillation as Lemus does. Level: 0 dBFS = 1 V at the mixer node (assumed), the small-signal gain at zero resonance normalised to unity.
// INPUT is the DRIVE (scaled back). ENV AMOUNT and the LFO move the cutoff in octaves; MODE (not on the original) mixes the stages.
// QUALITY x4 runs the circuit at four times the host rate (as the SH-101 model itself), x2 at twice; a change rebuilds the tables on the worker.
#pragma once

#include "spice/dry_delay.h"
#include "spice/ir3109/vcf_ir3109.h"
#include "spice/oversampler2x.h"
#include "spice_engine.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace vm {

struct Controls
{
    float cutoff = 6, resonance = 0, envAmount = 5, lfoRate = 5, lfoDepth = 0, mix = 10; // the panel, 0..10 (ENV 5 = none)
    int mode = 0;
    float input = 0, output = 0;
    int effect = 1, quality = 0, mono = 0; // quality 0 x4, 1 x2
};

inline double cutoffHz(double k) { return 20.0 * std::pow(1000.0, k / 10.0); }
inline double lfoHz(double k) { return 0.05 * std::pow(400.0, k / 10.0); }
inline double envOct(double k) { return (k - 5.0) * 0.8; }
inline double depthOct(double k) { return k * 0.4; }

class Unit
{
public:
    using Controls = vm::Controls;
    static constexpr int kMaxCh = 2, kTab = 96;
    static constexpr double kVref = 1.0, kRmix = 68e3;

    void prepare(double rate, const Controls& c)
    {
        fs_ = rate;
        envA_ = 1.0 - std::exp(-1.0 / (0.003 * fs_));
        envR_ = 1.0 - std::exp(-1.0 / (0.120 * fs_));
        sm_ = 1.0 - std::exp(-1.0 / (0.004 * fs_));
        tables(cur_, c.quality == 1 ? 2 : 4);
        bQ_ = c.quality == 1 ? 2 : 4;
        for (auto& v : vcf_) v.prepare(fs_ * cur_.os);
        cut_ = std::log2(cutoffHz(c.cutoff)); res_ = c.resonance; mix_ = c.mix * 0.1;
        reset();
    }
    void reset()
    {
        for (int ch = 0; ch < kMaxCh; ++ch)
        {
            vcf_[ch].reset();
            for (auto& o : os_[ch]) o.reset();
            env_[ch] = 0; y1p_[ch] = 0;
            dry_[ch].reset(dryDelay());
        }
        lfoPh_ = 0;
        noise_ = 0x9e3779b9u;
    }
    bool rebuild(const Controls& c)
    {
        const int q = c.quality == 1 ? 2 : 4;
        if (q == bQ_) return false;
        tables(slot_, q);
        bQ_ = q;
        return true;
    }
    void adopt()
    {
        cur_ = slot_;
        for (int ch = 0; ch < kMaxCh; ++ch) { vcf_[ch].prepare(fs_ * cur_.os); vcf_[ch].reset(); for (auto& o : os_[ch]) o.reset(); }
    }
    double sample(int ch, double x, double gi, const Controls& c)
    {
        if (ch == 0)
        {
            cut_ += sm_ * (std::log2(cutoffHz(c.cutoff)) - cut_);
            res_ += sm_ * (c.resonance - res_);
            mix_ += sm_ * (c.mix * 0.1 - mix_);
            lfo_ = depthOct(c.lfoDepth) * std::sin(lfoPh_);
            lfoPh_ += 2 * M_PI * lfoHz(c.lfoRate) / fs_;
            if (lfoPh_ > 2 * M_PI) lfoPh_ -= 2 * M_PI;
            mode_ = std::clamp(c.mode, 0, 4);
            for (int k = 0; k < kMaxCh; ++k) dry_[k].aim(dryDelay());
        }
        float dl, dz;
        dry_[ch].process(float(x), 0.0f, dl, dz);
        const double a = std::fabs(x * gi);
        env_[ch] += (a > env_[ch] ? envA_ : envR_) * (a - env_[ch]);
        const double hz = std::exp2(cut_ + envOct(c.envAmount) * std::min(1.0, env_[ch] * 4.0) + lfo_);
        const double fsS = fs_ * cur_.os;
        w0_ = 2 * M_PI * std::min(hz, 0.45 * fsS);
        double y = run(ch, x * gi, iAbcFor(hz), res_ * 0.1) / gi;
        const double ay = std::fabs(y);
        if (ay > 1.5) y = std::copysign(1.5 + 0.5 * std::tanh((ay - 1.5) / 0.5), y);
        return dl * (1.0 - mix_) + y * mix_;
    }
    double cutoffNow() const { return std::exp2(cut_ + lfo_); }

private:
    struct Tables
    {
        int os = 4;
        double lnI[kTab], lnF[kTab], norm = 1, cOff[4] = {0, 0, 0, 0}, cG[4] = {1, 1, 1, 1};
    };
    double dryDelay() const { return cur_.os == 2 ? 31.8 : 47.0; }

    static double iAbcIn(const Tables& t, double hz, double fsS)
    {
        const double lf = std::log(std::min(std::max(hz, 5.0), 0.45 * fsS));
        int k = 0;
        while (k < kTab - 2 && t.lnF[k + 1] < lf) ++k;
        const double u = (lf - t.lnF[k]) / (t.lnF[k + 1] - t.lnF[k]);
        return std::exp(t.lnI[k] + u * (t.lnI[k + 1] - t.lnI[k]));
    }
    double iAbcFor(double hz) const { return iAbcIn(cur_, hz, fs_ * cur_.os); }

    // the circuit rate, the table of pole frequency against bias current, the output normalisation and MODE's stage gains (worker or prepare)
    void tables(Tables& T, int os) const
    {
        T.os = os;
        const double fsS = fs_ * os;
        sh101::Ir3109Vcf t;
        t.prepare(fsS);
        for (int k = 0; k < kTab; ++k)
        {
            T.lnI[k] = std::log(1e-7) + (std::log(2e-3) - std::log(1e-7)) * k / (kTab - 1);
            T.lnF[k] = std::log(t.poleHz(std::exp(T.lnI[k])));
        }
        const double iA = iAbcIn(T, 8000.0, fsS), w = 2 * M_PI * 200.0 / fsS, v = 0.02;
        const int per = (int)std::lround(fsS / 200.0), n = per * 120, L = per * 40;
        double sr = 0, si = 0;
        for (int i = 0; i < n; ++i)
        {
            const double y = t.tick(iA, 0.0, v * std::sin(w * i), kRmix);
            if (i >= n - L) { sr += y * std::sin(w * i); si += y * std::cos(w * i); }
        }
        T.norm = v / (2.0 * std::sqrt(sr * sr + si * si) / L);
        t.reset();
        for (int i = 0; i < 20000; ++i) t.tick(iA, 0.0, 0.0, kRmix);
        for (int k = 0; k < 4; ++k) T.cOff[k] = t.cap(k);
        const double w5 = 2 * M_PI * 50.0 / fsS;
        const int p5 = (int)std::lround(fsS / 50.0), n5 = p5 * 30, L5 = p5 * 10;
        double cs[4] = {0, 0, 0, 0};
        for (int i = 0; i < n5; ++i)
        {
            t.tick(iA, 0.0, v * std::sin(w5 * i), kRmix);
            if (i >= n5 - L5) for (int k = 0; k < 4; ++k) cs[k] += (t.cap(k) - T.cOff[k]) * std::sin(w5 * i);
        }
        for (int k = 0; k < 4; ++k) { T.cG[k] = 2.0 * cs[k] / L5 / v; if (std::fabs(T.cG[k]) < 1e-6) T.cG[k] = 1.0; }
    }
    double circuitNoise()
    {
        double s = 0;
        for (int k = 0; k < 4; ++k) { noise_ ^= noise_ << 13; noise_ ^= noise_ >> 17; noise_ ^= noise_ << 5; s += double(noise_) / 4294967296.0 - 0.5; }
        return s * 20e-6 * 0.866;
    }
    double run(int ch, double x, double iAbc, double res)
    {
        const double vin = x * kVref;
        double a, b;
        os_[ch][0].interpolate(vin, a, b);
        if (cur_.os == 2)
        {
            const double ya = tickOne(ch, a, iAbc, res), yb = tickOne(ch, b, iAbc, res);
            return os_[ch][0].decimate(ya, yb) / kVref;
        }
        double a1, a2, b1, b2;
        os_[ch][1].interpolate(a, a1, a2);
        os_[ch][1].interpolate(b, b1, b2);
        const double y1 = tickOne(ch, a1, iAbc, res), y2 = tickOne(ch, a2, iAbc, res), y3 = tickOne(ch, b1, iAbc, res), y4 = tickOne(ch, b2, iAbc, res);
        const double ya = os_[ch][1].decimate(y1, y2), yb = os_[ch][1].decimate(y3, y4);
        return os_[ch][0].decimate(ya, yb) / kVref;
    }
    double tickOne(int ch, double v, double iAbc, double res)
    {
        const double y = vcf_[ch].tick(iAbc, res, v + circuitNoise(), kRmix) * cur_.norm;
        if (mode_ == 0) { y1p_[ch] = (vcf_[ch].cap(0) - cur_.cOff[0]) / cur_.cG[0]; return y; }
        double yk[4];
        for (int k = 0; k < 4; ++k) yk[k] = (vcf_[ch].cap(k) - cur_.cOff[k]) / cur_.cG[k];
        const double u = yk[0] + (yk[0] - y1p_[ch]) * fs_ * cur_.os / w0_;
        y1p_[ch] = yk[0];
        switch (mode_)
        {
        case 1: return yk[1];
        case 2: return 2.0 * (yk[0] - yk[1]);
        case 3: return u - 2.0 * yk[0] + yk[1];
        default: return u - 4.0 * yk[0] + 6.0 * yk[1] - 4.0 * yk[2] + yk[3];
        }
    }

    double fs_ = 48000, envA_ = 0.01, envR_ = 0.0002, sm_ = 0.005, lfoPh_ = 0, lfo_ = 0, cut_ = 10, res_ = 0, mix_ = 1, w0_ = 6283;
    double env_[kMaxCh] = {0, 0}, y1p_[kMaxCh] = {0, 0};
    int mode_ = 0, bQ_ = 4;
    uint32_t noise_ = 0x9e3779b9u;
    Tables cur_, slot_;
    sh101::Ir3109Vcf vcf_[kMaxCh];
    dk::Oversampler2x os_[kMaxCh][2];
    dry::Delay dry_[kMaxCh];
};

using Engine = spice::Engine<Unit>;

} // namespace vm
