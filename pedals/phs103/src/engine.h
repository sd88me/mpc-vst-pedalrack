// PHS-103: a circuit model of a Moog-style 6/12-stage OTA phaser pedal with wide-range LFO (the MF-103, BRD-10-011-340
// rev. B, 2003), in the Lemus manner: the op amp input stage is a netlist solved by the DK method with Newton
// (common/src/pedal_dsp.h); each phase stage is an LM13700 integrator (its input divider 22k / 2.2k, so the stage's current
// is tanh of a tenth of its input over 2 Vt) into its capacitor, made all-pass by the stage's resistors (y = 2 v - x). Each
// stage is solved by Newton every sample (trapezoidal rule); the RESONANCE loop round all of them is closed without a delay:
// the stages linearised at the last sample give the loop's input, then each stage is solved exactly. 2x oversampled.
//
//  in -> x2 -> U8-A DRIVE stage (TL072, 50k INPUT pot, 10k to ground: gain 1 to 6; R80 10k / C29 10n / R19 1M / C17 470p)
//     -> + <- RESONANCE (U9-A, LM13700) <- the last stage
//     -> 6 stages (U16-U18: IABC1) -> OUT 6 --- 6-STAGE
//     -> 6 more (U19-U21: IABC2)   -> OUT 12 -- 12-STAGE      (U11 4053)
//  AUDIO = (dry + phased) / 2 (the notches), AUX = (dry - phased) / 2 (the peaks there), each through OUTPUT LEVEL (U10).
//  The LFO (U14 / U15: a triangle, 250:1, LO 0.01-2.5 Hz or HI 1-250 Hz) and SWEEP drive the MPQ3906 exponential converters:
//  SWEEP moves the response over six octaves, AMOUNT the LFO's share of it. BYPASS: the clean input (the 4053), OUTPUT LEVEL
//  and DRIVE do not touch it.
#pragma once

#include "pedal_dsp.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace phs {

using pedal::ftanh;

enum Outputs { kAudio, kAux, kAudioAux, kStereo };

struct Controls
{
    float rate = 6.28f, amount = 2, sweep = 5, resonance = 0, drive = 0, output = 5;
    int hi = 0;          // LFO range: 0 LO (0.01-2.5 Hz), 1 HI (1-250 Hz)
    int twelve = 0;      // 0 6-STAGE, 1 12-STAGE
    int effect = 1;
    int outputs = kAudio;
    int lfoSync = 0, lfoDiv = 8;
};

// RATE's printed legend reads 1 to 250 (an octave a division); LO is a hundredth of it in Hz, HI the number itself.
inline double rateHz(double knob, int hi) { return std::pow(250.0, pedal::clamp(knob, 0.0, 10.0) / 10.0) * (hi ? 1.0 : 0.01); }
// SWEEP: the middle notch of the 6-stage response ("a little more than two octaves above middle C" at 5), six octaves over the knob.
inline double sweepHz(double knob) { return 1100.0 * std::exp2(0.6 * (pedal::clamp(knob, 0.0, 10.0) - 5.0)); }

constexpr double kStageDiv = 2.2e3 / (22e3 + 2.2e3); // the OTA's input divider (RN 22k / 2.2k)
constexpr double kG = kStageDiv / pedal::k2Vt;        // 1 / volts: the stage's tanh argument per volt across it
constexpr double kInto = 0.35;                         // the DRIVE stage's output into the first stage (an estimate)
constexpr double kResMax = 0.82;                       // the loop gain at RESONANCE 10 (high, sharp peaks; no oscillation)
constexpr double kLfoOctaves = 3.0;                    // AMOUNT 10: the LFO sweeps +-3 octaves (the full six-octave range)
constexpr double kNoise = 4e-6;
constexpr double kRail = 7.3;
static const pedal::DriveParts kDrive = {10e-9, 10e3, 1e6, 470e-12, 50e3, 10e3, 0.0, kRail, true};

// One phase stage: C dv/dt = I tanh(kG (x - v)) / kG-scaled, i.e. dv/dt = (w / kG) tanh(kG (x - v)); y = 2 v - x.
struct Stage
{
    double v = 0, f = 0, e = 0;  // capacitor voltage, its derivative, the voltage across the OTA at the last sample
    double t = 0, d = 1;         // tanh(kG e) and its slope there (kept from the last solve)
    double inv = 1;              // 1 / (1 + hh w d): the linearisation's, reused as Newton's derivative

    // The stage linearised round the last sample: v_new = alpha + beta x (for the loop).
    void linear(double w, double hh, double& alpha, double& beta)
    {
        const double F0 = w / kG * t, D = w * d;
        inv = 1 / (1 + hh * D);
        alpha = (v + hh * (f + F0 - D * e)) * inv;
        beta = hh * D * inv;
    }
    // Exactly, for input x: Newton (with the linearisation's slope: the guess is already within the step's curvature) from
    // the linear guess, to 10 nV. Returns y.
    double solve(double x, double w, double hh, double guess)
    {
        double vn = guess, slope = inv;
        for (int it = 0; it < 12; ++it)
        {
            t = ftanh(kG * (x - vn));
            if (it >= 2) slope = 1 / (1 + hh * w * (1 - t * t)); // driven hard: the slope here (Newton proper)
            const double dv = -(vn - v - hh * (w / kG * t + f)) * slope;
            vn += dv;
            if (std::fabs(dv) < 1e-8) { t -= (1 - t * t) * kG * dv; break; } // tanh at the end point, to first order
        }
        d = 1 - t * t;
        v = vn;
        f = w / kG * t;
        e = x - vn;
        return 2 * vn - x;
    }
};

struct Chain
{
    Stage st[12];
    double wet = 0; // the last output (for the loop's linearisation it is not needed: the loop is solved each sample)
    void reset()
    {
        for (auto& s : st) s = Stage();
        wet = 0;
    }
    // One sample through n stages with the resonance loop r, closed without a delay.
    double run(double u, int n, double w, double hh, double r)
    {
        double al[12], be[12], P = 1, Q = 0;
        for (int k = 0; k < n; ++k)
        {
            st[k].linear(w, hh, al[k], be[k]);
            // y_k = 2 (al + be x_k) - x_k = (2 be - 1) x_k + 2 al
            const double a = 2 * be[k] - 1, b = 2 * al[k];
            Q = a * Q + b;
            P = a * P;
        }
        double x = (u + r * Q) / (1 - r * P);
        for (int k = 0; k < n; ++k) x = st[k].solve(x, w, hh, al[k] + be[k] * x);
        wet = x;
        return x;
    }
};

class Engine
{
public:
    Controls c;

    void prepare(double hostRate)
    {
        hostRate_ = hostRate;
        fs_ = 2 * hostRate;
        T_ = 1.0 / fs_;
        drive_.build(kDrive, T_);
        for (int ch = 0; ch < 2; ++ch)
        {
            up_[ch].prepare(hostRate, 2, 20000);
            for (int k = 0; k < 2; ++k) down_[ch][k].prepare(hostRate, 2, 20000);
        }
        sweepG_.set(5, fs_);
        resG_.set(5, fs_);
        amtG_.set(5, fs_);
        outG_.set(5, fs_);
        bypG_.set(4, fs_); // the 4053 switches clean; a few ms so it does not click
        clearState();
        settle();
    }

    void settle()
    {
        drive_.setDrive(c.drive);
        sweepG_.jump(std::log2(sweepHz(c.sweep)));
        resG_.jump(c.resonance);
        amtG_.jump(c.amount);
        outG_.jump(outGain(c.output));
        bypG_.jump(c.effect ? 1.0 : 0.0);
    }

    void clearState()
    {
        for (int ch = 0; ch < 2; ++ch)
        {
            chain_[ch].reset();
            ds_[ch] = pedal::DriveStage::State();
            up_[ch].reset();
            for (int k = 0; k < 2; ++k) down_[ch][k].reset();
        }
    }

    void process(const float* inL, const float* inR, float* outL, float* outR, int n, const pedal::HostTime& ht)
    {
        drive_.setDrive(c.drive);
        const bool stereo = c.outputs == kStereo;
        const int chans = stereo ? 2 : 1, stages = c.twelve ? 12 : 6;
        // the LFO: free running at RATE, or locked to the song position (SYNC, while the MPC plays)
        const bool sync = c.lfoSync && ht.valid && ht.bpm > 0;
        const double beats = pedal::kDivBeats[pedal::clamp(c.lfoDiv, 0, pedal::kDivs - 1)];
        lfoHz_ = sync ? ht.bpm / 60.0 / beats : rateHz(c.rate, c.hi);
        if (sync && ht.playing) lfoPhase_ = std::fmod(ht.ppq / beats, 1.0);
        const double sweepT = std::log2(sweepHz(c.sweep)), outT = outGain(c.output), bypT = c.effect ? 1.0 : 0.0;
        const double hh = 0.5 * T_;
        for (int i = 0; i < n; ++i)
        {
            const double l = inL[i] * pedal::kVolts, r = inR[i] * pedal::kVolts;
            const double byp = bypG_.v;
            if (byp <= 0 && bypT <= 0) // bypassed and faded: the clean input, the circuit asleep
            {
                if (!asleep_) { clearState(); asleep_ = true; }
                outL[i] = (float)(l / pedal::kVolts);
                outR[i] = (float)(r / pedal::kVolts);
                lfoPhase_ = std::fmod(lfoPhase_ + lfoHz_ / hostRate_, 1.0);
                continue;
            }
            asleep_ = false;
            double xs[2][2];
            if (stereo)
            {
                up_[0].up(l, xs[0]);
                up_[1].up(r, xs[1]);
            }
            else
                up_[0].up(0.5 * (l + r), xs[0]);
            double ya[2][2], yb[2][2];
            for (int j = 0; j < 2; ++j)
            {
                lfoPhase_ += lfoHz_ * T_;
                if (lfoPhase_ >= 1) lfoPhase_ -= 1;
                const double tri = lfoPhase_ < 0.5 ? 4 * lfoPhase_ - 1 : 3 - 4 * lfoPhase_;
                const double oct = sweepG_.run(sweepT) + kLfoOctaves * amtG_.run(c.amount) / 10.0 * tri;
                const double hz = pedal::clamp(std::exp2(oct), 15.0, 0.2 * fs_);
                const double w = 2 * fs_ * std::tan(M_PI * hz * T_);
                const double res = kResMax * pedal::clamp(resG_.run(c.resonance), 0.0, 10.0) / 10.0;
                const double og = outG_.run(outT);
                if (std::fabs(bypG_.run(bypT) - bypT) < 1e-5) bypG_.jump(bypT); // (the fade ends: the circuit may sleep)
                for (int ch = 0; ch < chans; ++ch)
                {
                    const double dry = drive_.run(ds_[ch], xs[ch][j]);
                    const double u = dry * kInto + kNoise * noise_.gauss();
                    const double wet = chain_[ch].run(u, stages, w, hh, res) / kInto;
                    ya[ch][j] = pedal::rail(0.5 * (dry + wet) * og, kRail);
                    yb[ch][j] = pedal::rail(0.5 * (dry - wet) * og, kRail);
                }
            }
            double a0 = down_[0][0].down(ya[0]), b0 = down_[0][1].down(yb[0]);
            double oL, oR;
            switch (c.outputs)
            {
            case kAux: oL = oR = b0; break;
            case kAudioAux: oL = a0; oR = b0; break;
            case kStereo: oL = a0; oR = down_[1][0].down(ya[1]); break;
            default: oL = oR = a0; break;
            }
            outL[i] = (float)((byp * oL + (1 - byp) * l) / pedal::kVolts);
            outR[i] = (float)((byp * oR + (1 - byp) * r) / pedal::kVolts);
        }
    }

    double lfoHz() const { return lfoHz_; }
    bool asleep() const { return asleep_; }

private:
    // OUTPUT LEVEL (P6, 50k audio): unity at 5, +12 dB at 10.
    static double outGain(double knob) { const double x = pedal::clamp(knob, 0.0, 10.0) / 5.0; return x * x; }

    pedal::DriveStage drive_;
    pedal::DriveStage::State ds_[2];
    Chain chain_[2];
    rat::Oversampler up_[2], down_[2][2];
    pedal::Glide sweepG_, resG_, amtG_, outG_, bypG_;
    pedal::Noise noise_;
    double hostRate_ = 48000, fs_ = 96000, T_ = 1.0 / 96000;
    double lfoPhase_ = 0, lfoHz_ = 0.32;
    bool asleep_ = false;
};

} // namespace phs
