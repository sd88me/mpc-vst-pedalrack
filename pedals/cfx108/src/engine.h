// CFX-108: a circuit model of a Moog-style bucket-brigade chorus / flanger (the MF-108M Cluster Flux, BRD-10-011-362 rev B,
// 2011), in the Lemus manner: the analog path from the service schematic's parts, the BBDs as clocked bucket chains, the
// microcontroller's LFO and clock from the owner's manual. Volts throughout; 0 dBFS at the plugin's input is 1 V peak.
//
//  in L+R -> x2 -> U1-C DRIVE (TL074 inverting: (R3 1k + P1 50k audio) / R210 2.21k = -6.9 .. +27.25 dB; swings ~6 V)
//    -> dry: DIRECT MIX VCA (U5-B LM13700, R10 10k / R88 267 into the pair: tanh) ------------------------------------+
//    -> U11-A FEEDBACK SUMMING (R39 10k / R38 12.1k, D23/D24 2.4 V zeners + R62 2.21k: a soft limit near 2.7 V)      |
//         <- FEEDBACK VCA (U9-A/B LM13700 pair: + or - feedback, zero at mid-position) <- the BBD output               |
//    -> INPUT FILTER (6th-order Chebyshev 0.01 dB, 6.75 kHz: 6540 Hz Q 1.034, 7906 Hz Q 3.416, 4801 Hz Q 0.556)        |
//    -> U14 MN3009 (256 stages) -- FLANGE: its two outputs averaged -> U19-D (7132 Hz Q 1.034, x1.155)                |
//                                -- CHORUS: on through U27 MN3007 (1024 stages) -> U19-C (the same)                   |
//       clocked by the microcontroller, 12 - 200 kHz (delay = stages / 2 f_clock)                                     |
//    -> OUTPUT FILTER (7.36 kHz Chebyshev: 8621 Hz Q 3.416, 5235 Hz Q 0.556) -> DELAY MIX VCA (U6-B) -----------------+
//  L / MONO OUT = dry + wet (MIX crossfades the two VCAs); R OUT (the factory DIP setting) = dry - wet; OUTPUT LEVEL.
//  BYPASS: the input through a buffer (the effect's CD4053s open): bit-exact here, and the circuit rests.
//
// The microcontroller (TMS320F28033) reads the panel and makes the LFO and the BBD clock; its laws are from the manual:
// TIME 0.6 - 10 ms (FLANGE) / 5 - 50 ms (CHORUS) at LFO AMOUNT 0, the range narrowing as AMOUNT grows; LFO 0.05 - 50 Hz in
// six waves (+ smoothed random, MIDI only on the hardware); TAP TEMPO; MIDI clock sync (the MPC's tempo here); MIDI notes
// set the delay time (tuned combs); the delay time multiplier x2/x4/x8 (CC 75: lo-fi, the clock audible on the hardware).
// Hiss is always on (BBD noise, no compander on this unit).
#pragma once

#include "lemus/oversampler.h"
#include "pedal_dsp.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace cfx {

using pedal::ftanh;

enum Wave { kSine, kTriangle, kSquare, kSaw, kRamp, kStepped, kSmooth, kWaves };
enum ROut { kWetInverted, kDryInverted, kSameAsLeft };

// The front end's values, in panel units.
struct Controls
{
    float drive = 3, output = 5, mix = 5, time = 5, feedback = 5, rate = 3, amount = 3;
    int wave = kSine;
    int range = 1;      // 0 FLANGE, 1 CHORUS
    int effect = 1;     // 1 on, 0 bypassed
    int sync = 0;       // LFO follows the MPC's tempo
    int div = 8;        // pedal::kDivNames index (1/4)
    int rout = kWetInverted;
    int mult = 0;       // delay time x1, x2, x4, x8
    int notes = 1;      // MIDI notes set the delay time
};

constexpr int kStagesA = 256, kStagesB = 1024;   // MN3009, MN3007
constexpr int kPeriodsA = kStagesA / 2, kPeriodsB = kStagesB / 2;
constexpr double kClockMin = 12e3, kClockMax = 200e3;
constexpr double kFlangeMin = 0.6e-3, kFlangeMax = 10e-3, kChorusMin = 5e-3, kChorusMax = 50e-3;
constexpr double kRail = 6.0;               // TL074 on 15 V round the 7.5 V bias
constexpr double kOtaDiv = 267.0 / 10267.0; // LM13700 input dividers (R10 10k / R88 267)
constexpr double kLimit = 2.7;              // the summing amp's zeners (2.4 V + a diode drop)
constexpr double kLimitSlope = (10e3 * 2.21e3 / (10e3 + 2.21e3)) / 10e3; // past it: R39 || R62 over R39
constexpr double kBbdClip = 3.0;            // MN3009 / MN3007 input swing before the buckets saturate (an estimate)
constexpr double kSumGain = 10e3 / 12.1e3;  // R39 / R38
constexpr double kMaxDepth = 0.5;           // LFO AMOUNT 10 sweeps the whole range (half of it either side: an estimate)

inline double lfoHz(double knob) { return 0.05 * std::pow(1000.0, pedal::clamp(knob, 0.0, 10.0) / 10.0); }
inline double driveGain(double knob) { return (1e3 + 50e3 * pedal::audioTaper(pedal::clamp(knob, 0.0, 10.0) / 10.0)) / 2.21e3; }
inline double outputGain(double knob) { const double x = pedal::clamp(knob, 0.0, 10.0) / 5.0; return x * x; } // unity at mid
inline double rangeMin(int range) { return range ? kChorusMin : kFlangeMin; }
inline double rangeMax(int range) { return range ? kChorusMax : kFlangeMax; }
inline double stages(int range) { return range ? kStagesA + kStagesB : kStagesA; }
// The loop's gain at FEEDBACK k: zero at mid-position, unity 4 divisions either side ("oscillation typically begins at the
// 4th indicator lines"), 1.25 at the ends.
inline double loopGain(double k) { return 1.25 * (pedal::clamp(k, 0.0, 10.0) - 5.0) / 5.0; }

// A tuned comb: the note's period, folded by octaves into the range.
inline double noteDelay(int note, int range)
{
    double d = 1.0 / (440.0 * std::exp2((note - 69) / 12.0));
    while (d > rangeMax(range)) d *= 0.5;
    while (d < rangeMin(range)) d *= 2.0;
    return d;
}

// A cascade of biquads from (f0, Q) pairs, bilinear and prewarped: the active filters' sections.
inline void compileLowpass(const double (*fq)[2], int n, double fs, pedal::Biquads& b)
{
    b.n = n;
    for (int k = 0; k < n; ++k)
    {
        const double w = 2 * fs * std::tan(M_PI * fq[k][0] / fs);
        const double K = w / (2 * fs), Q = fq[k][1];
        const double a0 = 1 + K / Q + K * K;
        b.b0[k] = K * K / a0;
        b.b1[k] = 2 * K * K / a0;
        b.b2[k] = K * K / a0;
        b.a1[k] = 2 * (K * K - 1) / a0;
        b.a2[k] = (1 - K / Q + K * K) / a0;
    }
}

static const double kInputFilter[3][2] = {{6540.5, 1.034}, {7906.2, 3.416}, {4801.0, 0.556}};
static const double kOutputFilter[3][2] = {{7131.6, 1.034}, {8620.7, 3.416}, {5234.8, 0.556}}; // U19 + U19-A/B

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
        up_.prepare(hostRate, os_, 20000);
        for (auto& d : down_) d.prepare(hostRate, os_, 20000);
        compileLowpass(kInputFilter, 3, fs_, pre_);
        compileLowpass(kOutputFilter, 3, fs_, post_);
        smooth_ = 1 - std::exp(-1 / (0.010 * fs_));
        timeSmooth_ = 1 - std::exp(-1 / (0.030 * fs_));
        fade_ = 1 - std::exp(-1 / (0.004 * fs_));
        hpLoop_ = std::exp(-2 * M_PI * 20.0 / fs_); // C24 / C35 2.2 uF into ~10k: the loop's coupling (-0.6 dB at 20 Hz)
        quietLimit_ = (int)(0.5 * hostRate);
        clearState();
        settle();
    }

    void clearState()
    {
        up_.reset();
        for (auto& d : down_) d.reset();
        pre_.reset();
        post_.reset();
        std::fill(std::begin(ringA_), std::end(ringA_), 0.0f);
        std::fill(std::begin(ringB_), std::end(ringB_), 0.0f);
        posA_ = posB_ = 0;
        phase_ = 0;
        held_ = lastA_ = lastB_ = aOut_ = prevIn_ = 0;
        wet_ = fbX_ = fbY_ = 0;
    }

    // Jump the smoothed controls to their targets (a preset or a state load).
    void settle()
    {
        targets(pedal::HostTime());
        logT_ = logTarget_;
        gEff_ = c.effect ? 1 : 0;
        gFb_ = loopGain(c.feedback);
        gMix_ = c.mix / 10.0;
        gOut_ = outputGain(c.output);
        gDrive_ = driveGain(c.drive);
        range_ = c.range;
    }

    // TAP: three taps set the LFO's rate, more taps a running average; five seconds of none starts over.
    void tap()
    {
        const double now = (double)clock_ / hostRate_;
        if (taps_ > 0 && now - lastTap_ > 5.0) taps_ = 0, tapSum_ = 0, tapN_ = 0;
        if (taps_ > 0)
        {
            tapSum_ += now - lastTap_;
            ++tapN_;
        }
        lastTap_ = now;
        ++taps_;
        if (taps_ >= 3) tapRate_ = tapN_ / tapSum_;
    }
    void cancelTap() { tapRate_ = 0; taps_ = 0; tapSum_ = 0; tapN_ = 0; }
    double tappedRate() const { return tapRate_; }

    // A MIDI note sets the delay time (until TIME moves).
    void note(int n)
    {
        if (c.notes && n >= 0 && n <= 90) noteDelay_ = noteDelay(n, c.range);
    }
    void cancelNote() { noteDelay_ = 0; }

    void process(const float* inL, const float* inR, float* outL, float* outR, int n, const pedal::HostTime& ht)
    {
        targets(ht);
        if (c.sync && ht.valid && ht.playing) follow(ht);
        // bypassed and faded: the input, bit for bit; the circuit rests (and starts clean)
        if (!c.effect && gEff_ < 1e-4)
        {
            if (!asleep_) { asleep_ = true; clearState(); }
            if (outL != inL) std::memcpy(outL, inL, sizeof(float) * n);
            if (outR != inR) std::memcpy(outR, inR, sizeof(float) * n);
            gEff_ = 0;
            clock_ += n;
            return;
        }
        asleep_ = false;
        if (c.range != range_) { range_ = c.range; }
        double up[8], yl[8], yr[8];
        for (int i = 0; i < n; ++i)
        {
            const double x = 0.5 * ((double)inL[i] + inR[i]);
            up_.up(x * pedal::kVolts, up);
            for (int k = 0; k < os_; ++k) tick(up[k], yl[k], yr[k]);
            const double l = down_[0].down(yl) / pedal::kVolts, r = down_[1].down(yr) / pedal::kVolts;
            const double e = gEffHost_;
            outL[i] = (float)(e * l + (1 - e) * inL[i]);
            outR[i] = (float)(e * r + (1 - e) * inR[i]);
        }
        clock_ += n;
    }

    // for tests and readouts
    double delaySeconds() const { return std::exp2(logT_); }
    double clockHz() const { return fHz_; }
    double lfoRateHz() const { return lfoHz_; }
    bool asleep() const { return asleep_; }

private:
    void targets(const pedal::HostTime& ht)
    {
        const double lo = std::log2(rangeMin(c.range)), hi = std::log2(rangeMax(c.range));
        const double L = hi - lo;
        depth_ = kMaxDepth * L * c.amount / 10.0; // octaves either side
        double t;
        if (noteDelay_ > 0) t = pedal::clamp(std::log2(noteDelay_), lo + depth_, hi - depth_);
        else t = lo + depth_ + c.time / 10.0 * (L - 2 * depth_);
        logTarget_ = t + std::log2((double)(1 << pedal::clamp(c.mult, 0, 3)));
        if (c.sync)
        {
            const double bpm = ht.valid && ht.bpm > 20 ? ht.bpm : 120.0;
            lfoHz_ = 1.0 / (pedal::kDivBeats[pedal::clamp(c.div, 0, pedal::kDivs - 1)] * 60.0 / bpm);
        }
        else if (tapRate_ > 0) lfoHz_ = pedal::clamp(tapRate_, 0.025, 100.0);
        else lfoHz_ = lfoHz(c.rate);
    }

    void follow(const pedal::HostTime& ht) // synced and playing: the LFO's phase from the song position
    {
        const double beats = pedal::kDivBeats[pedal::clamp(c.div, 0, pedal::kDivs - 1)];
        double ph = std::fmod(ht.ppq / beats, 1.0);
        if (ph < 0) ph += 1;
        double d = ph - lfoPhase_;
        d -= std::round(d);
        if (std::fabs(d) > 0.02) lfoPhase_ = ph;
    }

    double lfo()
    {
        switch (c.wave)
        {
        case kSine: return std::sin(2 * M_PI * lfoPhase_);
        case kTriangle: return lfoPhase_ < 0.25 ? 4 * lfoPhase_ : lfoPhase_ < 0.75 ? 2 - 4 * lfoPhase_ : 4 * lfoPhase_ - 4;
        case kSquare: return lfoPhase_ < 0.5 ? 1.0 : -1.0;
        case kSaw: return 1 - 2 * lfoPhase_;
        case kRamp: return 2 * lfoPhase_ - 1;
        case kStepped: return sh_;
        default: return shSmooth_;
        }
    }

    // One sample at the circuit rate.
    void tick(double x, double& outL, double& outR)
    {
        gEff_ += ((c.effect ? 1.0 : 0.0) - gEff_) * fade_;
        gEffHost_ = gEff_;
        gFb_ += (loopGain(c.feedback) - gFb_) * smooth_;
        gMix_ += (c.mix / 10.0 - gMix_) * smooth_;
        gOut_ += (outputGain(c.output) - gOut_) * smooth_;
        gDrive_ += (driveGain(c.drive) - gDrive_) * smooth_;
        logT_ += (logTarget_ - logT_) * timeSmooth_;
        lfoPhase_ += lfoHz_ * T_;
        if (lfoPhase_ >= 1)
        {
            lfoPhase_ -= std::floor(lfoPhase_);
            sh_ = noise_.uniform();
        }
        shSmooth_ += (sh_ - shSmooth_) * std::min(1.0, 2 * M_PI * lfoHz_ * T_);
        if ((ctl_++ & 7) == 0 || c.wave != kSine) lfoV_ = lfo();
        // the clock: delay = stages / (2 f)
        const double d = std::exp2(logT_ + depth_ * lfoV_);
        fHz_ = pedal::clamp(stages(range_) / (2 * d), kClockMin / (1 << pedal::clamp(c.mult, 0, 3)), kClockMax);

        // DRIVE, the dry path
        const double dry = pedal::rail(-gDrive_ * x, kRail);
        // the feedback VCA (its coupling), the summing amp and its zeners
        const double fbIn = gFb_ * wet_;
        const double fb = hpLoop_ * (fbY_ + fbIn - fbX_);
        fbX_ = fbIn;
        fbY_ = fb;
        double s = kSumGain * dry + fb;
        const double a = std::fabs(s);
        if (a > kLimit - 0.3) // the zeners' knee: a smooth turn from slope 1 to R39 || R62
        {
            const double over = a - (kLimit - 0.3);
            s = std::copysign(kLimit - 0.3 + kLimitSlope * over + (1 - kLimitSlope) * 0.3 * std::tanh(over / 0.3), s);
        }
        const double in = pre_.run(s);

        // the bucket brigades: a sample in at each clock tick, the two outputs averaged; CHORUS runs on through the second
        double area = 0, at = 0;
        phase_ += fHz_ * T_;
        while (phase_ >= 1.0)
        {
            phase_ -= 1.0;
            const double tIn = pedal::clamp(1.0 - phase_ / (fHz_ * T_), 0.0, 1.0);
            double v = prevIn_ + (in - prevIn_) * tIn;
            v = kBbdClip * ftanh(v / kBbdClip);
            const double oa = ringA_[posA_];
            ringA_[posA_] = (float)v;
            posA_ = (posA_ + 1) % kPeriodsA;
            aOut_ = 0.5 * (oa + lastA_);
            lastA_ = oa;
            double o = aOut_;
            if (range_)
            {
                const double ob = ringB_[posB_];
                ringB_[posB_] = (float)aOut_;
                posB_ = (posB_ + 1) % kPeriodsB;
                o = 0.5 * (ob + lastB_);
                lastB_ = ob;
            }
            area += held_ * (tIn - at);
            at = tIn;
            held_ = o;
        }
        area += held_ * (1.0 - at);
        prevIn_ = in;
        const double bbd = area + 1.5e-4 * noise_.uniform(); // MN3009 / MN3007 noise (no compander here)
        wet_ = post_.run(bbd);

        // the mix VCAs, the output configuration, OUTPUT LEVEL, the output stages
        const double w = pedal::ota(wet_, kOtaDiv, gMix_), dd = pedal::ota(dry, kOtaDiv, 1 - gMix_);
        // the drive stage inverts; so does the summing amp, so the wet is in phase with the dry at the output (manual)
        const double l = -(dd + w);
        double r;
        switch (c.rout)
        {
        case kDryInverted: r = dd - w; break;
        case kSameAsLeft: r = l; break;
        default: r = -dd + w; break;
        }
        outL = pedal::rail(l * gOut_, kRail);
        outR = pedal::rail(r * gOut_, kRail);
    }

    double hostRate_ = 48000, fs_ = 96000, T_ = 1 / 96000.0;
    int os_ = 2;
    rat::Oversampler up_, down_[2];
    pedal::Biquads pre_, post_;
    float ringA_[kPeriodsA]{}, ringB_[kPeriodsB]{};
    int posA_ = 0, posB_ = 0, range_ = 1;
    double phase_ = 0, held_ = 0, lastA_ = 0, lastB_ = 0, aOut_ = 0, prevIn_ = 0;
    double wet_ = 0, fbX_ = 0, fbY_ = 0, hpLoop_ = 0;
    double smooth_ = 0, timeSmooth_ = 0, fade_ = 0;
    double gEff_ = 1, gEffHost_ = 1, gFb_ = 0, gMix_ = 0.5, gOut_ = 1, gDrive_ = 1;
    double logTarget_ = -7, logT_ = -7, depth_ = 0, fHz_ = 50e3;
    double lfoHz_ = 1, lfoPhase_ = 0, lfoV_ = 0, sh_ = 0, shSmooth_ = 0;
    double noteDelay_ = 0;
    unsigned ctl_ = 0;
    int quietLimit_ = 24000;
    bool asleep_ = false;
    pedal::Noise noise_;
    long long clock_ = 0;
    double lastTap_ = 0, tapSum_ = 0, tapRate_ = 0;
    int taps_ = 0, tapN_ = 0;
};

} // namespace cfx
