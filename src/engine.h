// BBD-104: a circuit model of a 1990s-2010s Moog-style bucket-brigade analog delay (the MF-104 "SD" / "Z" board set,
// BRD-10-011-360 rev E, with the MF-104M's panel functions), in the Lemus manner (github.com/lemus-dev/lemus):
// the analog stages are netlists of the real parts, discretised with the trapezoidal rule and solved with the nodal DK
// method (src/lemus/dk.h, from Lemus' RAT model), with Newton on the nonlinear op amp; the BBD is a clocked bucket chain.
// Volts throughout; 0 dBFS at the plugin's input is kVolts peak.
//
// Signal flow (one channel of delay line, as the hardware; the dry path is per channel):
//
//  in L/R -> x2 oversampling -> INPUT/DRIVE stage (U1-A TL072, 50k audio-taper DRIVE pot, 1.5k + 22u to ground, C1/R1/C2
//         input network; netlist + Newton on a slew-free macromodel whose output stage saturates ~1.5 V short of the rails)
//    dry ch -> DIRECT MIX VCA (LM13700, 150 R / 10k input attenuator: tanh) ----------------------------------+
//    (L+R)/2 -> DELAY VCA (effect on/off) -> U7-D sum <- FEEDBACK VCA <- delay out (6 Hz coupling)          |
//          -> anti-alias filter: 3 cascaded unity-gain Sallen-Key stages (U11/U12; the SHORT or LONG set)    |
//          -> SA572 compressor (2:1, rectifier attack/recovery) -> MN3005 x 2 (8192 stages = 4096 clock     |
//             periods, the two outputs averaged), clocked by the LM13700/LM311 VCO (SHORT 102.4-10.24 kHz,  |
//             LONG halves it: C43 across C55) with the LFO on its control voltage                         |
//          -> SA572 expander (1:2) -> reconstruction filter: 2 Sallen-Key stages (U19, SHORT or LONG set)   |
//          -> delay out -> DELAY MIX VCA ------------------------------------------------------------------> sum
//          -> OUTPUT LEVEL -> output op amp (rails) -> x2 down -> out (MIX: both sides; SPLIT: L mix, R delay out)
//
// Hiss and drift are always on (BBD noise inside the compander, a slow wander of the clock), as Lemus' rules ask.
#pragma once

#include "lemus/dk.h"
#include "lemus/oversampler.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace bbd {

constexpr double kVolts = 1.0;            // 0 dBFS = 1 V peak at the jacks (instrument / line level)
constexpr int kStages = 4096;             // clock periods through 2 x MN3005 (8192 buckets, two per period)
constexpr double kShortMin = 0.040, kShortMax = 0.400; // SHORT range at the clock's limits (LONG: twice)
constexpr double kRailV = 6.0;            // TL072 / LM324 swing round the 7.5 V bias on the 15 V supply
constexpr double kOtaScale = 2.0 * 0.02585 * 10150.0 / 150.0; // LM13700 input divider RN4 10k / RN3 150: tanh knee in volts
constexpr double kCompRef = 0.5;          // SA572 unity-gain level (average rectified volts)
constexpr double kCompMaxGain = 20.0;     // its DC feedback limits the gain of a quiet input
constexpr double kBbdClip = 2.0;          // MN3005 input swing before the buckets saturate

enum Wave { kSine, kTriangle, kSquare, kSaw, kRamp, kSampleHold, kSmoothSH, kWaves };

// The front end's values, in panel units.
struct Controls
{
    float drive = 0, time = 4, feedback = 3, output = 5, mix = 5, lfoRate = 4, lfoAmount = 0;
    int range = 0;      // 0 SHORT, 1 LONG
    int wave = kSine;
    int effect = 1;     // 1 on, 0 bypassed
    int spillover = 0;  // 1: bypass lets the line ring out
    int timeSync = 0, timeDiv = 4, lfoSync = 0, lfoDiv = 8;
    int outMode = 0;    // 0 MIX (both outputs), 1 SPLIT (L mix out, R delay out)
};

// Musical divisions for SYNC, in quarter notes.
static const char* const kDivNames[] = {"1/32", "1/16T", "1/16", "1/8T", "1/16D", "1/8", "1/4T", "1/8D", "1/4", "1/2T", "1/4D", "1/2", "1/1", "2/1", "4/1"};
static const double kDivBeats[] = {0.125, 1.0 / 6, 0.25, 1.0 / 3, 0.375, 0.5, 2.0 / 3, 0.75, 1.0, 4.0 / 3, 1.5, 2.0, 4.0, 8.0, 16.0};
constexpr int kDivs = (int)(sizeof kDivBeats / sizeof kDivBeats[0]);

struct HostTime
{
    bool valid = false, playing = false;
    double bpm = 120.0, ppq = 0.0;
};

inline double panelTime(double knob) { return kShortMin * std::pow(10.0, std::min(std::max(knob, 0.0), 10.0) / 10.0); } // SHORT seconds
inline double lfoHz(double knob) { return 0.05 * std::pow(1000.0, std::min(std::max(knob, 0.0), 10.0) / 10.0); }
inline double audioTaper(double x, double mid = 0.15) // a log pot: (b^x - 1) / (b - 1) with "mid" at half rotation
{
    const double b = ((1 - mid) / mid) * ((1 - mid) / mid);
    return (std::pow(b, x) - 1) / (b - 1);
}

// Soft rail limiting: linear up to lim - knee, then rounding into lim.
inline double rail(double v, double lim = kRailV, double knee = 1.0)
{
    const double a = std::fabs(v), s = lim - knee;
    if (a <= s) return v;
    return std::copysign(s + knee * std::tanh((a - s) / knee), v);
}
// tanh to about 2e-6 (a rational fit, clamped where it reaches 1): the OTAs' and buckets' curves, every sample.
inline double ftanh(double x)
{
    if (x > 4.97) return 1.0;
    if (x < -4.97) return -1.0;
    const double x2 = x * x;
    return x * (135135 + x2 * (17325 + x2 * (378 + x2))) / (135135 + x2 * (62370 + x2 * (3150 + 28 * x2)));
}
// An LM13700 VCA, unity small-signal gain at g = 1.
inline double ota(double v, double g) { return g * kOtaScale * ftanh(v / kOtaScale); }
// The op amp's output stage: linear to 85 % of its swing, then rounding into it (value and slope).
inline double knee(double x, double& slope)
{
    const double a = std::fabs(x), k = 0.85;
    if (a <= k) { slope = 1; return x; }
    const double t = ftanh((a - k) / (1 - k));
    slope = 1 - t * t;
    return std::copysign(k + (1 - k) * t, x);
}

// A cascade of second-order sections (transposed direct form II): the Sallen-Key stages below, each one's transfer function
// 1 / (s^2 R1 R2 Cf Cg + s Cg (R1 + R2) + 1) taken through the same trapezoidal rule the DK solver uses (s = 2/T (1 - z^-1) /
// (1 + z^-1)), so the response is the netlist's own; five multiplies a section instead of a dense 6 x 6 state update.
struct Biquads
{
    static constexpr int N = 3;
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

// Unity-gain Sallen-Key low-pass sections (the op amp a follower): {series R, second R, feedback C, ground C}.
struct SK { double r1, r2, cf, cg; };
// U11 / U12 (anti-alias, before the compressor) and U19 (reconstruction, after the expander), per range.
static const SK kPreShort[3] = {{22e3, 47e3, 12e-9, 270e-12}, {22e3, 47e3, 4.7e-9, 1e-9}, {15e3, 47e3, 3.9e-9, 2.7e-9}};
static const SK kPreLong[3] = {{22e3, 47e3, 27e-9, 560e-12}, {22e3, 47e3, 10e-9, 2.2e-9}, {13e3, 43e3, 8.2e-9, 5.6e-9}};
static const SK kPostShort[2] = {{15e3, 47e3, 10e-9, 390e-12}, {15e3, 47e3, 3.9e-9, 2.2e-9}};
static const SK kPostLong[2] = {{15e3, 47e3, 18e-9, 820e-12}, {15e3, 47e3, 8.2e-9, 4.7e-9}};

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

// The input buffer and DRIVE stage, U1-A: a non-inverting TL072 stage, its gain 1 + P1 / (R3 + 1/sC3).
// The op amp: a transconductance gm (open-loop gain gm Ro = 2e5) into a 50 ohm output, its current limited by tanh so
// the output saturates round kRailV: the one nonlinear port, solved by Newton every sample (1 sensed voltage, 1 current).
class DriveStage
{
public:
    void build(double T)
    {
        net_ = rat::Netlist();
        net_.source("in", "0");
        net_.capacitor("in", "a", 0.047e-6); // C1
        net_.resistor("a", "p", 10e3);       // R1
        net_.resistor("p", "0", 1e6);        // R2 (to the bias: AC ground)
        net_.capacitor("p", "0", 220e-12);   // C2
        pot_ = net_.resistor("o", "n", 20.0); // P1, 50k audio taper (as a rheostat) + its 20 ohm end
        net_.resistor("n", "m", 1.5e3);      // R3
        net_.capacitor("m", "0", 22e-6);     // C3
        net_.resistor("o", "0", kRo);        // the output stage's Norton resistance
        net_.sense("p", "n");
        net_.inject("o", "0");
        net_.output("o", "0");
        T_ = T;
        compile(0.0);
    }
    void setDrive(double knob) // 0..10
    {
        const double r = 20.0 + 50e3 * audioTaper(knob / 10.0);
        if (std::fabs(r - net_.resistance(pot_)) < 1e-6 * r) return;
        compile(knob);
    }
    struct State { double z[4] = {0, 0, 0, 0}, v = 0; };
    double run(State& s, double u) const
    {
        const auto& m = m_;
        double p = m.E[0][0] * u;
        for (int k = 0; k < m.nz; ++k) p += m.D[0][k] * s.z[k];
        const double F = m.F[0][0];
        // Start from the linear solution: inside the output stage's linear region it is the answer (one evaluation
        // confirms it); past it, Newton from the last sample's.
        const double lin = p / (1 - F * kGm);
        double v = std::fabs(kGm * lin) < 0.85 * kImax ? lin : s.v, i = 0;
        for (int it = 0; it < 40; ++it)
        {
            double slope;
            i = kImax * knee(kGm * v / kImax, slope);
            const double di = kGm * slope, r = v - p - F * i;
            double dv = r / (F * di - 1);
            dv = std::min(std::max(dv, -0.5), 0.5);
            if (std::fabs(dv) * kGm * kRo < 1e-6) { i += di * dv; v += dv; break; } // 1 uV at the output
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
    static constexpr double kRo = 50.0, kGm = 2e5 / kRo, kImax = kRailV / kRo;
    void compile(double knob)
    {
        net_.setResistance(pot_, 20.0 + 50e3 * audioTaper(knob / 10.0));
        c_.compile(net_, T_, m_);
    }
    rat::Netlist net_;
    rat::DKCompiler c_;
    rat::DKMatrices m_;
    int pot_ = 0;
    double T_ = 1.0 / 96000;
};

// SA572 gain cell + rectifier, as compressor (2:1, the rectifier on the output) or expander (1:2, on the input).
struct Compander
{
    double env = kCompRef, att = 0, rel = 0;
    void prepare(double fs) { att = 1 - std::exp(-1 / (0.003 * fs)); rel = 1 - std::exp(-1 / (0.040 * fs)); }
    void track(double a) { env += (a > env ? att : rel) * (a - env); }
    double compress(double x)
    {
        const double y = x * kCompRef / std::max(env, kCompRef / kCompMaxGain);
        track(std::fabs(y) * 0.6366); // the rectifier's average of a sine's peak
        return y;
    }
    double expand(double x)
    {
        track(std::fabs(x) * 0.6366);
        return x * env / kCompRef;
    }
};

class Engine
{
public:
    Controls c;

    void prepare(double hostRate)
    {
        hostRate_ = hostRate;
        os_ = hostRate <= 50000 ? 2 : 1;
        fs_ = hostRate * os_;
        T_ = 1.0 / fs_;
        for (int ch = 0; ch < 2; ++ch) up_[ch].prepare(hostRate, os_, 20000);
        for (int ch = 0; ch < 4; ++ch) down_[ch].prepare(hostRate, os_, 20000);
        hostFade_ = 1 - std::exp(-1 / (0.005 * hostRate));
        drive_.build(T_);
        drive_.setDrive(c.drive);
        driveNow_ = c.drive;
        for (int r = 0; r < 2; ++r)
        {
            compileSallenKey(r ? kPreLong : kPreShort, 3, T_, pre_[r]);
            compileSallenKey(r ? kPostLong : kPostShort, 2, T_, post_[r]);
        }
        comp_.prepare(fs_);
        exp_.prepare(fs_);
        smooth_ = 1 - std::exp(-1 / (0.010 * fs_));
        timeSmooth_ = 1 - std::exp(-1 / (0.040 * fs_));
        cvSmooth_ = 1 - std::exp(-1 / (0.0008 * fs_));
        fadeSmooth_ = 1 - std::exp(-1 / (0.005 * fs_));
        hpLoop_ = std::exp(-2 * M_PI * 6.0 / fs_);
        hpOut_ = std::exp(-2 * M_PI * 8.0 / fs_);
        reset();
    }

    void reset()
    {
        clearState();
        asleep_ = false;
        settle();
    }

    // The circuit's memory: the line, the filters, the compander and the couplings (not the controls).
    void clearState()
    {
        for (auto& s : dstate_) s = DriveStage::State();
        split_ = false;
        for (int r = 0; r < 2; ++r) { pre_[r].reset(); post_[r].reset(); }
        for (int ch = 0; ch < 2; ++ch) up_[ch].reset();
        for (int ch = 0; ch < 4; ++ch) down_[ch].reset();
        std::fill(std::begin(ring_), std::end(ring_), 0.0f);
        pos_ = 0;
        phase_ = 0;
        held_ = lastOut_ = 0;
        cPrev_ = 0;
        comp_.env = exp_.env = kCompRef / kCompMaxGain;
        wet_ = 0;
        loopHpX_ = loopHpY_ = outHpX_ = outHpY_ = 0;
        tailWas_ = false;
    }

    // Jump the smoothed controls to their targets (after a reset or a preset load while stopped).
    void settle()
    {
        computeTargets(HostTime());
        logT_ = logTarget_;
        cv_ = logT_;
        gEff_ = gBypass_ = c.effect ? 1 : 0;
        gSpill_ = c.spillover ? 1 : 0;
        gFb_ = fbTarget(), gMix_ = c.mix / 10.0, gOut_ = outTarget();
        cvCtl_ = cv_;
        fHz_ = kStages / std::exp2(cv_) / (c.range ? 2.0 : 1.0);
        ctl_ = 0;
    }

    // A tap of TAP TEMPO, at the start of the block. target: 0 TIME, 1 LFO RATE.
    void tap(int target)
    {
        const double now = (double)clock_ / hostRate_;
        if (tapCount_ > 0 && now - lastTap_ > 5.0) tapCount_ = 0; // wait five seconds and start over
        if (tapCount_ > 0)
        {
            const double d = now - lastTap_;
            tapSum_ += d;
            tapN_++;
        }
        else tapSum_ = 0, tapN_ = 0;
        lastTap_ = now;
        tapCount_++;
        if (tapCount_ >= 3 && tapN_ > 0)
        {
            const double q = tapSum_ / tapN_;
            if (target == 0) tapTime_ = q;
            else tapRate_ = 1.0 / q;
        }
    }
    void cancelTap(int target) { (target == 0 ? tapTime_ : tapRate_) = 0; }
    double tappedTime() const { return tapTime_; }
    double tappedRate() const { return tapRate_; }

    // The delay time now (seconds), for the display.
    double delaySeconds() const { return std::exp2(logT_) * (c.range ? 2.0 : 1.0); }

    // in: 1 or 2 channels; out: 2 channels.
    void process(const float* inL, const float* inR, float* outL, float* outR, int n, const HostTime& ht)
    {
        computeTargets(ht);
        if (std::fabs(c.drive - driveNow_) > 1e-4) // smoothed, recompiled every 64 samples while it moves
        {
            driveNow_ += (c.drive - driveNow_) * std::min(1.0, n / (0.02 * hostRate_));
            if (std::fabs(c.drive - driveNow_) < 0.01) driveNow_ = c.drive;
            drive_.setDrive(driveNow_);
        }
        // The circuit runs oversampled; the bypass (a plain buffer in the hardware) is mixed in at the host rate so a
        // bypassed signal comes out exactly as it went in. Bypassed with no spillover (and faded out) the circuit does not
        // run at all: the input goes through, and the line starts empty when the effect comes back (as a cut line does).
        double xs[2][8], ys[4][8];
        const double on = c.effect ? 1.0 : 0.0, spill = c.spillover ? 1.0 : 0.0;
        for (int i = 0; i < n; ++i)
        {
            const double inl = sanitize(inL[i]), inr = sanitize(inR ? inR[i] : inL[i]);
            if (asleep_)
            {
                if (on == 0.0 && spill == 0.0)
                {
                    lfoPhase_ += lfoHz_ / hostRate_; // the LFO keeps its place
                    if (lfoPhase_ >= 1) { lfoPhase_ -= std::floor(lfoPhase_); sh_ = noise(); }
                    outL[i] = (float)flush(inl);
                    outR[i] = (float)flush(inr);
                    continue;
                }
                wake();
            }
            up_[0].up(inl * kVolts, xs[0]);
            up_[1].up(inr * kVolts, xs[1]);
            for (int k = 0; k < os_; ++k) tick(xs[0][k], xs[1][k], ys[0][k], ys[1][k], ys[2][k], ys[3][k]);
            const double ol = down_[0].down(ys[0]) / kVolts, orr = down_[1].down(ys[1]) / kVolts;
            double tl = 0, tr = 0;
            if (spill > 0.0 || gSpill_ > 0.0) // the line's tail is only heard in spillover
            {
                if (!tailWas_) { down_[2].reset(); down_[3].reset(); tailWas_ = true; }
                tl = down_[2].down(ys[2]) / kVolts;
                tr = down_[3].down(ys[3]) / kVolts;
            }
            else tailWas_ = false;
            gBypass_ += (on - gBypass_) * hostFade_;
            gSpill_ += (spill - gSpill_) * hostFade_;
            if (gBypass_ > 0.99999 && on == 1.0) gBypass_ = 1.0;
            if (gBypass_ < 1e-5 && on == 0.0) gBypass_ = 0.0;
            if (gSpill_ < 1e-5 && spill == 0.0) gSpill_ = 0.0;
            outL[i] = (float)flush(gBypass_ * ol + (1 - gBypass_) * (inl + gSpill_ * tl));
            outR[i] = (float)flush(gBypass_ * orr + (1 - gBypass_) * (inr + gSpill_ * tr));
            if (gBypass_ == 0.0 && gSpill_ == 0.0 && on == 0.0 && spill == 0.0) asleep_ = true;
        }
        clock_ += n;
        if (ht.valid && ht.playing && c.lfoSync) lfoFollow(ht, n);
    }

    // For tests.
    bool asleep() const { return asleep_; }
    double clockHz() const { return kStages / std::exp2(cv_) / (c.range ? 2.0 : 1.0); }

private:
    // The effect comes back after a sleep: an empty line, the controls where they are now (the gates fade in).
    void wake()
    {
        asleep_ = false;
        clearState();
        logT_ = logTarget_;
        cv_ = logT_;
        gEff_ = 0;
        gFb_ = fbTarget(), gMix_ = c.mix / 10.0, gOut_ = outTarget();
        cvCtl_ = cv_;
        fHz_ = kStages / std::exp2(cv_) / (c.range ? 2.0 : 1.0);
        ctl_ = 0;
    }

    static double sanitize(float x) { return std::isfinite(x) ? std::min(std::max((double)x, -8.0), 8.0) : 0.0; }
    static double flush(double x) { return std::fabs(x) < 1e-20 ? 0.0 : x; }

    double fbTarget() const { return 1.25 * c.feedback / 10.0; } // the loop reaches unity near 8, as the panel says
    double outTarget() const { const double x = c.output / 10.0; return 4 * x * x; }

    void computeTargets(const HostTime& ht)
    {
        const double L = std::log2(kShortMax / kShortMin);
        double d = c.lfoAmount / 10.0; // LFO depth, octaves of clock
        d = std::min(d, L * 0.45);
        depth_ = d;
        const double scale = c.range ? 2.0 : 1.0;
        double t = 0; // a delay asked for in seconds (SYNC, or tapped): it may reach an octave past the range ("illegal" tempos)
        if (c.timeSync)
        {
            const double bpm = ht.valid && ht.bpm > 20 ? ht.bpm : 120.0;
            t = kDivBeats[std::min(std::max(c.timeDiv, 0), kDivs - 1)] * 60.0 / bpm;
        }
        else if (tapTime_ > 0) t = tapTime_;
        if (t > 0)
            logTarget_ = std::min(std::max(std::log2(t / scale), std::log2(kShortMin) + d - 1.0), std::log2(kShortMax) - d + 1.0);
        else // the knob: the range shrinks as the LFO's depth grows, so the sweep stays inside the clock's limits
            logTarget_ = std::log2(kShortMin) + d + c.time / 10.0 * (L - 2 * d);
        if (c.lfoSync)
        {
            const double bpm = ht.valid && ht.bpm > 20 ? ht.bpm : 120.0;
            lfoHz_ = 1.0 / (kDivBeats[std::min(std::max(c.lfoDiv, 0), kDivs - 1)] * 60.0 / bpm);
        }
        else if (tapRate_ > 0) lfoHz_ = std::min(std::max(tapRate_, 0.025), 100.0);
        else lfoHz_ = lfoHz(c.lfoRate);
    }

    void lfoFollow(const HostTime& ht, int) // synced and playing: the LFO's phase from the song position
    {
        const double beats = kDivBeats[std::min(std::max(c.lfoDiv, 0), kDivs - 1)];
        double ph = std::fmod(ht.ppq / beats, 1.0);
        if (ph < 0) ph += 1;
        double diff = ph - lfoPhase_;
        diff -= std::round(diff);
        if (std::fabs(diff) > 0.02) lfoPhase_ = ph; // re-anchor at a locate; small errors run free
    }

    double lfoValue(double ph)
    {
        switch (c.wave)
        {
        case kSine: return std::sin(2 * M_PI * ph);
        case kTriangle: return ph < 0.25 ? 4 * ph : ph < 0.75 ? 2 - 4 * ph : 4 * ph - 4;
        case kSquare: return ph < 0.5 ? 1.0 : -1.0;
        case kSaw: return 1 - 2 * ph;  // up at once, down slowly
        case kRamp: return 2 * ph - 1; // up slowly, down at once
        case kSampleHold: return sh_;
        default: return shSmooth_;
        }
    }

    double noise() // xorshift, uniform -1..1
    {
#ifdef BBD_NO_NOISE // tests/engine_compare.cpp: the hiss differs between two engines that draw in another order
        return 0.0;
#endif
        rng_ ^= rng_ << 13;
        rng_ ^= rng_ >> 7;
        rng_ ^= rng_ << 17;
        return (double)(int64_t)rng_ * (1.0 / 9.2233720368547758e18);
    }

    // One sample at the circuit rate.
    void tick(double inL, double inR, double& outL, double& outR, double& tailL, double& tailR)
    {
        // controls, slewed as the hardware's RC-filtered control voltages
        gEff_ += ((c.effect ? 1.0 : 0.0) - gEff_) * fadeSmooth_;
        gFb_ += (fbTarget() - gFb_) * smooth_;
        gMix_ += (c.mix / 10.0 - gMix_) * smooth_;
        gOut_ += (outTarget() - gOut_) * smooth_;
        logT_ += (logTarget_ - logT_) * timeSmooth_;
        // the LFO
        lfoPhase_ += lfoHz_ * T_;
        if (lfoPhase_ >= 1)
        {
            lfoPhase_ -= std::floor(lfoPhase_);
            sh_ = noise();
        }
        shSmooth_ += (sh_ - shSmooth_) * std::min(1.0, 4 * lfoHz_ * T_ * 2 * M_PI);
        if ((ctl_++ & 7) == 0) // control rate: the sine (the one waveform that costs), the clock's wander, the clock itself (exp2)
        {                      // for the next 8 samples
            if (c.wave == kSine) lfoV_ = lfoValue(lfoPhase_ + 3.5 * lfoHz_ * T_); // the value in the middle of those samples
            drift_ += (noise() * (0.0015 / 2.8284271) - drift_) * (8 * 0.5 * T_); // the clock's slow wander, about 0.1 %
            const double mid = cv_ + 0.5 * (cv_ - cvCtl_); // where the control voltage will be in the middle of the segment
            cvCtl_ = cv_;
            fHz_ = kStages / std::exp2(mid) / (c.range ? 2.0 : 1.0);
        }
        if (c.wave != kSine) lfoV_ = lfoValue(lfoPhase_); // the other waves are a compare or two: every sample, edges on the sample
        cv_ += (logT_ + depth_ * lfoV_ + drift_ - cv_) * cvSmooth_;
        const double f = fHz_;

        // input stage and the dry path, per channel
        // (a mono source, the same on both sides since the last reset: the left stage serves both, exactly)
        if (!split_ && inL != inR) { dstate_[1] = dstate_[0]; split_ = true; }
        const double dl = drive_.run(dstate_[0], inL);
        const double dr = split_ ? drive_.run(dstate_[1], inR) : dl;
        const double mono = 0.5 * (dl + dr);

        // into the delay line: the DELAY VCA, the FEEDBACK VCA (its coupling cap), the U7-D sum
        const double fbIn = ota(wet_, gFb_);
        const double fb = hpLoop_ * (loopHpY_ + fbIn - loopHpX_);
        loopHpX_ = fbIn;
        loopHpY_ = fb;
        const double line = rail(ota(mono, gEff_) + fb);
        const int r = c.range ? 1 : 0;
        const double pre = pre_[r].run(line);
        const double comp = rail(comp_.compress(pre));

        // the bucket brigade: every clock period one sample in at the tick's moment, one out (the two outputs averaged)
        double area = 0, at = 0;
        phase_ += f * T_;
        while (phase_ >= 1.0)
        {
            phase_ -= 1.0;
            const double frac = 1.0 - phase_ / (f * T_); // where in this sample the tick falls (0..1)
            const double tIn = std::min(std::max(frac, 0.0), 1.0);
            double x = cPrev_ + (comp - cPrev_) * tIn;
            x = kBbdClip * ftanh(x / kBbdClip) + 0.02 * x * x / kBbdClip; // bucket saturation, a little even order
            const double old = ring_[pos_];
            ring_[pos_] = (float)x;
            pos_ = (pos_ + 1) & (kStages - 1);
            area += held_ * (tIn - at);
            at = tIn;
            held_ = 0.5 * (old + lastOut_);
            lastOut_ = old;
        }
        area += held_ * (1.0 - at);
        cPrev_ = comp;
        const double bbd = area + 4e-4 * noise(); // bucket noise, under the compander
        const double ex = rail(exp_.expand(bbd));
        double w = post_[r].run(ex) + 2e-5 * noise();
        const double wy = hpOut_ * (outHpY_ + w - outHpX_); // output coupling
        outHpX_ = w;
        outHpY_ = wy;
        wet_ = wy;

        // the mix (DIRECT MIX / DELAY MIX VCAs, complementary currents), OUTPUT LEVEL, the output op amp; bypass and spillover
        const double wetMix = ota(wy, gMix_);
        double ml = ota(dl, 1 - gMix_) + wetMix, mr = ota(dr, 1 - gMix_) + wetMix;
        const double delayOut = rail(wy * gOut_);
        ml = rail(ml * gOut_);
        mr = rail(mr * gOut_);
        // what a bypassed unit in SPILLOVER still plays (the line's tail; the dry input is added at the host rate)
        tailL = rail(wetMix * gOut_);
        tailR = c.outMode == 1 ? delayOut : tailL;
        if (c.outMode == 1) mr = delayOut;
        outL = ml;
        outR = mr;
    }

    double hostRate_ = 48000, fs_ = 96000, T_ = 1 / 96000.0;
    int os_ = 2;
    rat::Oversampler up_[2], down_[4];
    DriveStage drive_;
    DriveStage::State dstate_[2];
    double driveNow_ = 0;
    bool split_ = false;
    Biquads pre_[2], post_[2];
    Compander comp_, exp_;
    float ring_[kStages]{};
    int pos_ = 0;
    double phase_ = 0, held_ = 0, lastOut_ = 0, cPrev_ = 0, wet_ = 0;
    double loopHpX_ = 0, loopHpY_ = 0, outHpX_ = 0, outHpY_ = 0, hpLoop_ = 0, hpOut_ = 0;
    double smooth_ = 0, timeSmooth_ = 0, cvSmooth_ = 0, fadeSmooth_ = 0;
    double gBypass_ = 1, gSpill_ = 0, hostFade_ = 0.004;
    double gEff_ = 1, gFb_ = 0, gMix_ = 0.5, gOut_ = 1;
    double logTarget_ = -4, logT_ = -4, cv_ = -4, depth_ = 0, drift_ = 0;
    double lfoHz_ = 1, lfoPhase_ = 0, sh_ = 0, shSmooth_ = 0, lfoV_ = 0, cvCtl_ = -4, fHz_ = 1000;
    unsigned ctl_ = 0;
    bool asleep_ = false, tailWas_ = false;
    uint64_t rng_ = 0x9E3779B97F4A7C15ull;
    long long clock_ = 0;
    double lastTap_ = 0, tapSum_ = 0, tapTime_ = 0, tapRate_ = 0;
    int tapCount_ = 0, tapN_ = 0;
};

} // namespace bbd
