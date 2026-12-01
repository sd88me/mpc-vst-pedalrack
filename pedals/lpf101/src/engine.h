// LPF-101: a circuit model of a Moog-style transistor-ladder lowpass filter pedal with envelope follower (the MF-101,
// schematic 11-320C rev. 2003), in the Lemus manner (github.com/lemus-dev/lemus): the op amp input stage is a netlist solved
// with the nodal DK method and Newton (common/src/pedal_dsp.h), the ladder is the four differential stages' nodal equations
// (each stage's collector current tanh of its base voltage over 2 Vt, into its capacitor) with the resonance OTA, discretised
// with the trapezoidal rule and solved by Newton every sample, as Lemus' TB-303 solves its ladder. Volts throughout.
//
//  in -> x2 -> U1-A DRIVE stage (TL072, 50k DRIVE pot, 1.5k to ground: gain 1 to 34; C1 10n / R1 10k / C2 470p / R2 1M)
//     -> R30 47k into the ladder's input pair (U8, LM3086), base network ~1k: about 1/48 of the stage's output
//     -> 4 ladder stages (U6/U7, LM3086 pairs, C7-C10) at the pole frequency set by CUTOFF and the envelope
//     <- U11-B resonance OTA (LM13700, RESONANCE pot sets its current) from the 4th stage, through C11 to the other base
//     -> 4-POLE: the 4th stage through U10 / 2-POLE: the 2nd stage through U11-A   (S2)
//     -> U12-A filtered VCA (LM13700, 680 R / 680 R input divider: tanh) --+
//  DRIVE out -> R47 100k / R48 680 -> U12-B direct VCA -------------------+-> R49 10k || C21 1n -> U1-B -> x2 down -> out
//     MIX pot -> Q3/Q4 pair: the two VCAs' currents crossfade; BYPASS (4024 latch) forces it all to the direct VCA, through
//     R51 4.7k / C20 22u (0.1 s, click-free). The DRIVE stage stays in the path in bypass, as the manual says.
//
//  Envelope follower: DRIVE out / 2 -> U2-A/B full-wave rectifier (x2) -> D4 into C4 47n (SMOOTH: + C24 220n), discharged by
//     R12 470k + (R11 2.2M || D7) -> U2-C -> R68 4.7k into C23 2.2u (SMOOTH: + C22 10u) -> R25 4.7k / R26 100 -> U5 CA3080 whose
//     current (AMOUNT) feeds the ladder's exponential converter: up to about five octaves.
//
// Hiss is always on (a few microvolts at the ladder's input): it is also what starts self-oscillation.
#pragma once

#include "pedal_dsp.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace lpf {

using pedal::ftanh;

// The front end's values, in panel units.
struct Controls
{
    float drive = 0, cutoff = 5, resonance = 0, amount = 0, mix = 10, output = 0; // output: dB (the plugin's trim)
    int smooth = 1;   // 1 SMOOTH, 0 FAST
    int poles = 1;    // 1 4-POLE, 0 2-POLE
    int effect = 1;   // 1 on, 0 bypassed
    int mono = 0;     // 1: L+R through one circuit (half the CPU), 0: two circuits, one per side
};

// CUTOFF's printed legend: 15 Hz counter-clockwise, 500 Hz at mid rotation, 12 kHz clockwise, an octave a division.
static const double kCutoffLegend[11] = {15, 30, 60, 120, 250, 500, 1000, 2000, 4000, 8000, 12000};
inline double cutoffHz(double knob)
{
    const double k = pedal::clamp(knob, 0.0, 10.0);
    const int i = std::min((int)k, 9);
    const double t = k - i;
    return kCutoffLegend[i] * std::pow(kCutoffLegend[i + 1] / kCutoffLegend[i], t);
}

constexpr double kInDiv = 1.0 / 48.0;        // R30 47k into the ladder's ~1k base network
constexpr double kNoise = 4e-6;              // the ladder input's hiss, volts rms
constexpr double kFbHpHz = 1.5;              // C11's coupling of the resonance into the input pair: low enough that RESONANCE past 8 oscillates down to 15 Hz, as the manual says (an estimate)
constexpr double kFbSat = 0.25;              // U11-B's input range, in 2 Vt units of the 4th stage (saturates the loop)
constexpr double kWetV = 0.046;              // the selected stage's output at U12-A's input, volts per 2 Vt unit (75 mV p-p test point)
constexpr double kDryDiv = 680.0 / (100e3 + 680.0); // R47 / R48
constexpr double kVcaOut = 3.23;             // U12's output (volts at R49) when its input saturates: 4 V p-p at the test point
constexpr double kDryMakeup = 2.74;          // the direct path brought to the filtered path's small-signal level (see the plan)
constexpr double kOutHz = 1.0 / (2 * M_PI * 10e3 * 1e-9); // R49 / C21
constexpr double kRail = 7.3;                // TL072 swing on the 9 V supply and its inverter
constexpr double kEnvOctaves = 6.0;          // the envelope's reach at full AMOUNT, saturated ("as much as five octaves" at a strong input)
constexpr double kEnvDiv = 100.0 / 4800.0;   // R25 / R26 into U5

static const pedal::DriveParts kDrive = {10e-9, 10e3, 1e6, 470e-12, 50e3, 1.5e3, 0.0, kRail, true};

// The four ladder stages and the resonance loop, in 2 Vt units (s = cap voltage / 2 Vt). Each stage:
//   ds_k/dt = w (tanh(s_{k-1}) - tanh(s_k)),   s_0 = u_in - k * tanh(kFbSat * hp(s_4)) / kFbSat
// with w the pole's angular frequency (prewarped). Trapezoidal rule, Newton on s_1..s_4 from an Adams-Bashforth guess; the
// Jacobian is lower bidiagonal plus the feedback's corner entry, eliminated directly.
struct Ladder
{
    double s[4]{}, f[4]{}, fp[4]{};
    pedal::OnePoleHP hp;
    int lastIters = 0;

    void reset()
    {
        std::memset(s, 0, sizeof s);
        std::memset(f, 0, sizeof f);
        std::memset(fp, 0, sizeof fp);
        hp.reset();
    }

    // One sample: u (input, 2 Vt units), w (rad/s, prewarped), k (feedback), h (step). Returns nothing; s holds the stages.
    void step(double u, double w, double k, double h)
    {
        const double hh = 0.5 * h, aW = hp.a(), bW = hp.b();
        double sn[4];
        for (int i = 0; i < 4; ++i) sn[i] = s[i] + h * (1.5 * f[i] - 0.5 * fp[i]);
        double t[5], d[5], dv[4] = {0, 0, 0, 0}, dfb = 0;
        int it = 0;
        bool converged = false;
        for (; it < 12; ++it)
        {
            const double wv = aW * sn[3] + bW, tf = ftanh(kFbSat * wv);
            const double fb = k * tf / kFbSat;
            dfb = k * (1 - tf * tf) * aW;
            t[0] = ftanh(u - fb);
            for (int i = 0; i < 4; ++i) t[i + 1] = ftanh(sn[i]);
            for (int i = 0; i < 5; ++i) d[i] = 1 - t[i] * t[i];
            double F[4];
            for (int i = 0; i < 4; ++i) F[i] = sn[i] - s[i] - hh * (w * (t[i] - t[i + 1]) + f[i]);
            const double c = hh * w;
            const double j11 = 1 + c * d[1], j14 = c * d[0] * dfb;
            const double j21 = -c * d[1], j22 = 1 + c * d[2];
            const double j32 = -c * d[2], j33 = 1 + c * d[3];
            const double j43 = -c * d[3], j44 = 1 + c * d[4];
            const double a1 = -F[0] / j11, b1 = -j14 / j11;
            const double a2 = (-F[1] - j21 * a1) / j22, b2 = -j21 * b1 / j22;
            const double a3 = (-F[2] - j32 * a2) / j33, b3 = -j32 * b2 / j33;
            const double d4 = (-F[3] - j43 * a3) / (j44 + j43 * b3);
            dv[0] = a1 + b1 * d4;
            dv[1] = a2 + b2 * d4;
            dv[2] = a3 + b3 * d4;
            dv[3] = d4;
            double big = 0;
            for (int i = 0; i < 4; ++i)
            {
                sn[i] += pedal::clamp(dv[i], -1.0, 1.0);
                big = std::max(big, std::fabs(dv[i]));
            }
            // 2e-7 of 2 Vt = 10 nV on a ladder capacitor: Newton's next step would be below 1e-12 (it converges quadratically)
            if (big < 2e-7) { converged = true; break; }
        }
        lastIters = it + 1;
        // commit: the derivatives at the new point. After a converged step the tanh terms move by first order only (the
        // error is the step squared, < 1e-13), as Lemus' TB-303 ladder does; otherwise they are evaluated again.
        double tn[5];
        if (converged)
        {
            tn[0] = t[0] - d[0] * dfb * dv[3];
            for (int i = 0; i < 4; ++i) tn[i + 1] = t[i + 1] + d[i + 1] * dv[i];
        }
        else
        {
            const double wv = aW * sn[3] + bW;
            tn[0] = ftanh(u - k * ftanh(kFbSat * wv) / kFbSat);
            for (int i = 0; i < 4; ++i) tn[i + 1] = ftanh(sn[i]);
        }
        for (int i = 0; i < 4; ++i)
        {
            fp[i] = f[i];
            f[i] = w * (tn[i] - tn[i + 1]);
            s[i] = sn[i];
        }
        hp.process(s[3]);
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
            down_[ch].prepare(hostRate, 2, 20000);
            ch_[ch].lad.hp.set(kFbHpHz, fs_);
            ch_[ch].out.set(kOutHz, fs_);
        }
        cutG_.set(3, fs_);
        resG_.set(3, fs_);
        mixG_.set(3, fs_);
        bypG_.set(100, fs_); // R51 / C20
        outG_.set(5, fs_);
        clearState();
        settle();
    }

    // The controls jump to their values (after a state load).
    void settle()
    {
        drive_.setDrive(c.drive);
        cutG_.jump(std::log2(cutoffHz(c.cutoff)));
        resG_.jump(c.resonance);
        mixG_.jump(mixLaw(c.mix));
        bypG_.jump(c.effect ? 1.0 : 0.0);
        outG_.jump(std::pow(10.0, c.output / 20.0));
    }

    void clearState()
    {
        for (auto& h : ch_)
        {
            h.ds = pedal::DriveStage::State();
            h.lad.reset();
            h.out.reset();
        }
        for (int ch = 0; ch < 2; ++ch)
        {
            up_[ch].reset();
            down_[ch].reset();
        }
        env1_ = env2_ = 0;
    }

    void process(const float* inL, const float* inR, float* outL, float* outR, int n)
    {
        drive_.setDrive(c.drive);
        const bool mono = c.mono != 0;
        const int chans = mono ? 1 : 2;
        const double smoothC = c.smooth ? 47e-9 + 220e-9 : 47e-9, smoothC2 = c.smooth ? 2.2e-6 + 10e-6 : 2.2e-6;
        const double kAtt = 1 - std::exp(-T_ / (c.smooth ? 1.5e-3 : 0.3e-3)); // D4 charging from U2-B
        const double k2 = 1 - std::exp(-T_ / (4.7e3 * smoothC2));
        const double cutT = std::log2(cutoffHz(c.cutoff)), mixT = mixLaw(c.mix), bypT = c.effect ? 1.0 : 0.0,
                     outT = std::pow(10.0, c.output / 20.0);
        for (int i = 0; i < n; ++i)
        {
            double xs[2][2];
            if (mono)
                up_[0].up(0.5 * ((double)inL[i] + (double)inR[i]) * pedal::kVolts, xs[0]);
            else
            {
                up_[0].up(inL[i] * pedal::kVolts, xs[0]);
                up_[1].up(inR[i] * pedal::kVolts, xs[1]);
            }
            double ys[2][2];
            for (int j = 0; j < 2; ++j)
            {
                // the DRIVE stage, then the envelope follower on the louder side
                double dv[2] = {0, 0}, rect = 0;
                for (int ch = 0; ch < chans; ++ch)
                {
                    dv[ch] = drive_.run(ch_[ch].ds, xs[ch][j]);
                    rect = std::max(rect, std::fabs(dv[ch]));
                }
                envelope(rect, smoothC, kAtt, k2);
                const double oct = kEnvOctaves * (c.amount / 10.0) * ftanh(env2_ * kEnvDiv / pedal::k2Vt);
                const double lf = cutG_.run(cutT) + std::max(oct, 0.0);
                const double hz = std::min(std::exp2(lf), 0.22 * fs_);
                const double w = 2 * fs_ * std::tan(M_PI * hz * T_);
                const double k = 0.5 * std::max(resG_.run(c.resonance), 0.0); // 4 (self-oscillation) at 8
                const double wet = mixG_.run(mixT) * bypG_.run(bypT), dry = 1 - wet;
                const double og = outG_.run(outT);
                for (int ch = 0; ch < chans; ++ch)
                {
                    Chan& h = ch_[ch];
                    double sel = 0;
                    if (wet > 1e-7)
                    {
                        const double u = (dv[ch] * kInDiv + kNoise * noise_.gauss()) / pedal::k2Vt;
                        h.lad.step(u, w, k, T_);
                        sel = c.poles ? h.lad.s[3] : h.lad.s[1];
                        h.asleep = false;
                    }
                    else if (!h.asleep) // all dry: the ladder rests (and starts clean when the mix comes back)
                    {
                        h.lad.reset();
                        h.asleep = true;
                    }
                    const double vw = wet * kVcaOut * ftanh(sel * kWetV / pedal::k2Vt);
                    const double vd = dry * kDryMakeup * kVcaOut * ftanh(dv[ch] * kDryDiv / pedal::k2Vt);
                    ys[ch][j] = pedal::rail(h.out.process(vw + vd), kRail) * og;
                }
            }
            const double l = down_[0].down(ys[0]) / pedal::kVolts;
            outL[i] = (float)l;
            outR[i] = mono ? (float)l : (float)(down_[1].down(ys[1]) / pedal::kVolts);
        }
    }

    // Read by the tests and the front end.
    double envelopeVolts() const { return env2_; }
    double cutoffNow() const { return std::exp2(cutG_.v); }
    int lastIterations() const { return ch_[0].lad.lastIters; }
    const Ladder& ladder(int ch) const { return ch_[ch].lad; }

private:
    struct Chan
    {
        pedal::DriveStage::State ds;
        Ladder lad;
        pedal::OnePoleLP out;
        bool asleep = false;
    };

    // MIX: the Q3/Q4 pair (R53/R55 470 R degeneration) under the pot's +-0.45 V: linear in the middle, all one side at the ends.
    static double mixLaw(double knob)
    {
        const double x = pedal::clamp(knob / 10.0, 0.0, 1.0) - 0.5;
        return 0.5 + 0.5 * std::tanh(2.6 * x) / std::tanh(1.3);
    }

    // D4 into C4 (+ C24), discharged by R12 + (R11 || D7); then R68 into C23 (+ C22).
    void envelope(double rect, double cap, double kAtt, double k2)
    {
        if (rect > env1_) env1_ += (rect - env1_) * kAtt;
        const double vd = 0.45 * std::tanh(env1_ * (2.2e6 / 2.67e6) / 0.45); // D7 conducting above ~0.45 V
        env1_ -= T_ / cap * (env1_ - vd) / 470e3;
        if (env1_ < 0) env1_ = 0;
        env2_ += (env1_ - env2_) * k2;
    }

    pedal::DriveStage drive_;
    Chan ch_[2];
    rat::Oversampler up_[2], down_[2];
    pedal::Glide cutG_, resG_, mixG_, bypG_, outG_;
    pedal::Noise noise_;
    double hostRate_ = 48000, fs_ = 96000, T_ = 1.0 / 96000;
    double env1_ = 0, env2_ = 0;
};

} // namespace lpf
