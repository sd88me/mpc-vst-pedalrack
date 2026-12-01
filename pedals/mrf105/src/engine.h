// MRF-105: a circuit model of a Moog-style multiple resonance filter array with pattern animation (the MF-105 MuRF:
// analog board BRD-10-011-480 rev. H, digital board -485, 2004-05), in the Lemus manner where it is analog and as the
// manual describes where it is the microprocessor's.
//
//  in -> x2 -> U3-A input amplifier (gain set by DRIVE through the U2 VCA in its feedback; the op amp's rails)
//     -> 8 multiple-feedback band-pass filters (LM837; R in, R to ground, R feedback, two equal C: the schematic's values,
//        200 Hz ... 3.4 kHz, Q about 6) whose centre frequency SHIFT raises by up to ~30 %: a 70 kHz rectangle switches
//        1.8k across the ground resistor and 270k across the feedback one (CD4066), so the filter sees their average
//        conductance, set by the duty cycle (BANK A: the SWEEP control; BANK B: a sine LFO)
//     -> 8 VCAs (BC850 pairs: soft tanh), each opened by its envelope x its slider x the common F_CONTROL (OUTPUT, MIX)
//     -> odd filters to the LEFT sum, even to the RIGHT (STEREO), or all to both (MONO)
//  the direct VCA (D_CONTROL: MIX and OUTPUT) adds the input to both. BYPASS: the clean input (U6).
//  Animation (the C8051F005's job, re-created from the manual): a step clock at RATE (or TAP x 2, or the MPC's tempo); on each
//  step every filter whose row in the PATTERN (manual Appendix A, src/patterns.h) has a hit starts its envelope; the envelope's
//  attack and decay are fractions of the step that ENVELOPE morphs (manual figure 11: choppy, smooth decay, tremolo, swirling
//  crossfades, "backwards"). Each row loops at its own length.
// The filters are linear (an ideal op amp: a bilinear biquad of the netlist's transfer function, refreshed when SHIFT moves);
// the op amp rails and the VCAs are the nonlinear parts. 2x oversampled. Volts throughout.
#pragma once

#include "pedal_dsp.h"
#include "patterns.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace mrf {

using pedal::ftanh;

struct Controls
{
    float slider[8] = {10, 10, 10, 10, 10, 10, 10, 10};
    float envelope = 2, rate = 5, mix = 10, drive = 0, output = 5, sweep = 0;
    int pattern = 1;      // 0..11 (the switch's position - 1)
    int bank = 0;         // 0 A, 1 B/LFO
    int effect = 1;
    int stereo = 0;       // 0 MONO (all filters on both), 1 STEREO (odd left, even right)
    int sync = 0, div = 2;
};

// The filters (FILT/VCA_1..8): input R, ground R, feedback R, the two capacitors.
struct Mfb { double r1, r2, r3, c; };
static const Mfb kFilters[8] = {
    {21.5e3, 649, 97.6e3, 100e-9}, {21.0e3, 634, 95.3e3, 68e-9}, {20.5e3, 619, 90.9e3, 47e-9}, {19.1e3, 576, 86.6e3, 33e-9},
    {19.1e3, 576, 86.6e3, 22e-9},  {18.7e3, 562, 84.5e3, 15e-9}, {18.7e3, 562, 84.5e3, 10e-9}, {18.7e3, 562, 82.5e3, 6.8e-9}};
static const char* const kBandNames[8] = {"200", "300", "450", "675", "1K", "1.5K", "2.2K", "3.4K"};
constexpr double kShiftR2 = 1.8e3, kShiftR3 = 270e3; // the CD4066-switched resistors

// The centre frequency of filter k at SHIFT duty d (0..1).
inline double centreHz(int k, double d)
{
    const Mfb& f = kFilters[k];
    const double g2 = 1 / f.r2 + d / kShiftR2, g3 = 1 / f.r3 + d / kShiftR3;
    return std::sqrt((1 / f.r1 + g2) * g3) / (2 * M_PI * f.c);
}

// RATE: steps per second, 0.25 to 25 (an estimate: the manual gives no range).
inline double stepsPerSecond(double knob) { return 0.25 * std::pow(100.0, pedal::clamp(knob, 0.0, 10.0) / 10.0); }

// ENVELOPE (manual figure 11): attack and decay as fractions of a step. 0 choppy (sharp attack, short decay), 2 a sharp attack
// and a quick smooth decay, 5 attack = decay (tremolo), 6 both long (crossfading, swirly), 8 a fast smooth attack and an abrupt
// decay ("backwards"), 10 a long attack and an abrupt decay. Between the points, log-linear.
inline void envelopeShape(double knob, double& attack, double& decay)
{
    static const double K[] = {0, 2, 4, 5, 6, 7, 8, 10};
    static const double A[] = {0.01, 0.01, 0.2, 0.6, 1.3, 1.2, 0.6, 2.0};
    static const double D[] = {0.15, 0.6, 0.8, 0.6, 1.3, 0.6, 0.05, 0.03};
    const double k = pedal::clamp(knob, 0.0, 10.0);
    int i = 0;
    while (i < 6 && k > K[i + 1]) ++i;
    const double t = (k - K[i]) / (K[i + 1] - K[i]);
    attack = std::exp(std::log(A[i]) * (1 - t) + std::log(A[i + 1]) * t);
    decay = std::exp(std::log(D[i]) * (1 - t) + std::log(D[i + 1]) * t);
}

constexpr double kRail = 7.5;          // LM837 / TL072 swing
constexpr double kVca = 1.5;           // the VCA pairs' soft limit, volts at the filter output (an estimate)
constexpr double kFilterSum = 0.62;    // the output amplifiers' scale: all sliders up, no animation ~ unity broadband (measured)
constexpr double kNoise = 4e-6;

struct Biquad
{
    double b0 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0; // (b1 = 0: a band-pass)
    double run(double x)
    {
        const double y = b0 * x + z1;
        z1 = -a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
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
        up_.prepare(hostRate, 2, 20000);
        for (auto& d : down_) d.prepare(hostRate, 2, 20000);
        mixG_.set(5, fs_);
        outG_.set(5, fs_);
        bypG_.set(4, fs_);
        driveG_.set(5, fs_);
        for (auto& g : slideG_) g.set(5, fs_);
        clearState();
        settle();
    }

    void settle()
    {
        mixG_.jump(c.mix / 10.0);
        outG_.jump(outGain(c.output));
        bypG_.jump(c.effect ? 1.0 : 0.0);
        driveG_.jump(driveGain(c.drive));
        for (int k = 0; k < 8; ++k) slideG_[k].jump(c.slider[k] / 10.0);
        duty_ = -1;
    }

    void clearState()
    {
        for (auto& f : flt_) f.z1 = f.z2 = 0;
        for (auto& e : env_) e = Env();
        up_.reset();
        for (auto& d : down_) d.reset();
        duty_ = -1;
    }

    // TAP (audio thread): three taps set the step rate to twice the tapped one (the manual).
    void tap()
    {
        const double now = clock_;
        if (tapN_ > 0 && now - taps_[(tapN_ - 1) % 3] > 2.0 * hostRate_) tapN_ = 0; // a pause starts again
        taps_[tapN_ % 3] = now;
        ++tapN_;
        if (tapN_ >= 3)
        {
            const double a = taps_[(tapN_ - 1) % 3], b = taps_[(tapN_ - 3) % 3];
            const double interval = (a - b) / 2.0 / hostRate_;
            if (interval > 0.05) tapSteps_ = 2.0 / interval;
        }
    }
    void cancelTap() { tapSteps_ = 0; tapN_ = 0; }
    double tappedSteps() const { return tapSteps_; }

    void process(const float* inL, const float* inR, float* outL, float* outR, int n, const pedal::HostTime& ht)
    {
        const Pattern& pat = kPatterns[pedal::clamp(c.bank, 0, 1) * 12 + pedal::clamp(c.pattern, 0, 11)];
        const bool animate = c.pattern > 0;
        // the step clock: the MPC's song position (SYNC, while it plays), else TAP, else RATE
        const bool sync = c.sync && ht.valid && ht.bpm > 0;
        const double beats = pedal::kDivBeats[pedal::clamp(c.div, 0, pedal::kDivs - 1)];
        steps_ = sync ? ht.bpm / 60.0 / beats : tapSteps_ > 0 ? tapSteps_ : stepsPerSecond(c.rate);
        double att, dec;
        envelopeShape(c.envelope, att, dec);
        const double stepT = 1.0 / steps_;
        const double attRate = T_ / std::max(att * stepT, 1e-4);           // per oversampled sample
        const double decK = std::exp(-T_ / std::max(dec * stepT / 3, 1e-4)); // to 5 % over the decay
        int longest = 1;
        for (int r = 0; r < 8; ++r) longest = std::max(longest, (int)std::strlen(pat.rows[r]));
        const double lfoHz = (animate ? steps_ / longest : 0.5) * std::exp2((c.sweep - 5.0) / 2.5);
        long syncStep = sync && ht.playing ? (long)std::floor(ht.ppq / beats + 1e-9) : -1;
        const double outT = outGain(c.output), bypT = c.effect ? 1.0 : 0.0, mixT = c.mix / 10.0, drvT = driveGain(c.drive);
        for (int i = 0; i < n; ++i)
        {
            const double l = inL[i] * pedal::kVolts, r = inR[i] * pedal::kVolts;
            clock_ += 1;
            // the sequencer runs whether bypassed or not (it keeps time with the music)
            bool fire = false;
            if (syncStep >= 0)
            {
                const long s = (long)std::floor((ht.ppq + (double)i / hostRate_ * ht.bpm / 60.0) / beats + 1e-9);
                if (s != lastSync_) { lastSync_ = s; step_ = s; fire = true; }
            }
            else
            {
                stepPhase_ += steps_ / hostRate_;
                if (stepPhase_ >= 1) { stepPhase_ -= std::floor(stepPhase_); ++step_; fire = true; }
            }
            if (fire && animate)
                for (int k = 0; k < 8; ++k)
                {
                    const char* row = pat.rows[k];
                    const long len = (long)std::strlen(row);
                    if (len > 0 && row[((step_ % len) + len) % len] == '1') env_[k].attacking = true;
                }
            lfoPhase_ += lfoHz / hostRate_;
            lfoPhase_ -= std::floor(lfoPhase_);
            const double byp = bypG_.v;
            if (byp <= 0 && bypT <= 0)
            {
                if (!asleep_) { clearState(); asleep_ = true; }
                outL[i] = (float)(l / pedal::kVolts);
                outR[i] = (float)(r / pedal::kVolts);
                continue;
            }
            asleep_ = false;
            // SHIFT: BANK A the SWEEP control, BANK B the sine LFO over the whole duty range; the filters follow it
            const double duty = c.bank ? 0.5 - 0.5 * std::cos(2 * M_PI * lfoPhase_) : pedal::clamp(c.sweep / 10.0, 0.0, 1.0);
            if (std::fabs(duty - duty_) > 2e-4) compile(duty);
            double xs[2];
            up_.up(0.5 * (l + r), xs);
            double yl[2], yr[2];
            for (int j = 0; j < 2; ++j)
            {
                const double g = driveG_.run(drvT);
                const double audio = pedal::rail(xs[j] * g + kNoise * noise_.gauss(), kRail);
                double sl = 0, sr = 0;
                for (int k = 0; k < 8; ++k)
                {
                    Env& e = env_[k];
                    if (!animate) e.v = 1;
                    else if (e.attacking)
                    {
                        e.v += attRate;
                        if (e.v >= 1) { e.v = 1; e.attacking = false; }
                    }
                    else
                        e.v *= decK;
                    const double y = pedal::rail(flt_[k].run(audio), kRail);
                    const double v = kVca * ftanh(y / kVca) * e.v * slideG_[k].run(c.slider[k] / 10.0);
                    if (c.stereo && (k & 1)) sr += v;
                    else sl += v;
                }
                if (!c.stereo) sr = sl;
                const double og = outG_.run(outT), m = mixG_.run(mixT);
                bypG_.run(bypT);
                if (std::fabs(bypG_.v - bypT) < 1e-5) bypG_.jump(bypT);
                const double dry = audio / g; // the direct VCA takes the input stage's output at unity
                yl[j] = pedal::rail((m * kFilterSum * sl + (1 - m) * dry) * og, kRail);
                yr[j] = pedal::rail((m * kFilterSum * sr + (1 - m) * dry) * og, kRail);
            }
            const double ol = down_[0].down(yl), orr = down_[1].down(yr);
            outL[i] = (float)((byp * ol + (1 - byp) * l) / pedal::kVolts);
            outR[i] = (float)((byp * orr + (1 - byp) * r) / pedal::kVolts);
        }
    }

    // Read by the tests and the front end.
    double steps() const { return steps_; }
    long step() const { return step_; }
    double envelope(int k) const { return env_[k].v; }
    double duty() const { return duty_; }
    bool asleep() const { return asleep_; }

private:
    struct Env { double v = 0; bool attacking = false; };

    static double outGain(double knob) { const double x = pedal::clamp(knob, 0.0, 10.0) / 5.0; return x * x; }
    // DRIVE: the input amplifier's gain, 1 to 10 (the U2 VCA in its feedback; audio law)
    static double driveGain(double knob) { return 1 + 9 * pedal::audioTaper(pedal::clamp(knob, 0.0, 10.0) / 10.0); }

    // The eight filters' biquads at SHIFT duty d: H(s) = -(s / R1 C) / (s^2 + s 2 G3 / C + (1/R1 + G2) G3 / C^2), bilinear,
    // prewarped at the centre.
    void compile(double d)
    {
        duty_ = d;
        for (int k = 0; k < 8; ++k)
        {
            const Mfb& f = kFilters[k];
            const double g2 = 1 / f.r2 + d / kShiftR2, g3 = 1 / f.r3 + d / kShiftR3;
            const double a = 1 / (f.r1 * f.c), b = 2 * g3 / f.c, cc = (1 / f.r1 + g2) * g3 / (f.c * f.c);
            const double w0 = std::sqrt(cc), K = w0 / std::tan(w0 * T_ / 2);
            const double a0 = K * K + b * K + cc;
            flt_[k].b0 = -a * K / a0;
            flt_[k].b2 = a * K / a0;
            flt_[k].a1 = (2 * cc - 2 * K * K) / a0;
            flt_[k].a2 = (K * K - b * K + cc) / a0;
        }
    }

    Biquad flt_[8];
    Env env_[8];
    rat::Oversampler up_, down_[2];
    pedal::Glide mixG_, outG_, bypG_, driveG_, slideG_[8];
    pedal::Noise noise_;
    double hostRate_ = 48000, fs_ = 96000, T_ = 1.0 / 96000;
    double steps_ = 2.5, stepPhase_ = 0, lfoPhase_ = 0, duty_ = -1, clock_ = 0;
    long step_ = -1, lastSync_ = -1000000;
    double taps_[3] = {0, 0, 0}, tapSteps_ = 0;
    int tapN_ = 0;
    bool asleep_ = false;
};

} // namespace mrf
