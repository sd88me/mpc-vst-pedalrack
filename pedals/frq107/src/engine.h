// FRQ-107: a circuit model of a Moog-style sync-oscillator pedal (the MF-107 FreqBox, schematic 11-370 rev A6, 2007), in
// the Lemus manner: the analog stages from the schematic's parts, the VCO as its exponential converter and reset core,
// band-limited where a discrete-time model needs it. Volts throughout; 0 dBFS at the plugin's input is 1 V peak.
//
//  in L+R -> x2 -> R13 10k / R22 10k || C45 10n (1/2, 3.2 kHz) -> U1-C DRIVE (1 + (R48 470 + P1 50k audio) / R56 2.2k;
//            TL074 on +-5 V: swings ~3.5 V) = DRIVE OUT, which feeds four things:
//    1 the dry: U1-D (diode limiter, ~1.3 V) -> U4-A direct mix VCA
//    2 the envelope follower: U5-A/B full-wave -> D9 into C12 47n (release R20 470k, R15 2.2M || D7: fast while loud,
//      slow when quiet) -> U5-C = ENV OUT; R10 4.7k / C10 10u = the VCO's envelope CV (47 ms); U6-D's gate (a quiet input
//      shuts the VCO's VCA); U9-A/B: the VCO's VCA follows ENV OUT (+0.164 V while the gate is open)
//    3 FM: R79 47k / R78 680 -> U11-B (FM AMOUNT) -> C34 0.22u (72 Hz) into the exponential converter
//    4 sync: U3-B (gain 6900, D15/D16 clamp) -> U3-C Sallen-Key low-pass (12k / 13k / 47n / 47n, gain 2: 271 Hz, Q 0.96)
//      -> U3-D comparator -> CD4049s, C29: a pulse at each rising zero crossing of the input's fundamental
//  VCO: FREQ (25 Hz - 1.6 kHz) + ENV AMOUNT x U11-A (up to 8 octaves; the OTA saturates) + FM -> SSM2210 exponential
//    converter -> C37 ramp, reset by U21-B at the top or by a sync pulse (SYNC on) -> waveshaper (U14, U10-B): triangle ->
//    sawtooth -> square -> pulse as WAVE turns -> +-2.5 V -> U10-A VCA (R93 47k / R92 680: tanh) -> U4-B effect mix VCA
//  MIX: Q3/Q4 split the two VCAs' currents -> R9 100k || C6 1500p (1.06 kHz) -> OUTPUT LEVEL -> U1-B -> x2 down -> out
//  BYPASS: the buffered input (bit-exact here); the circuit rests.
#pragma once

#include "lemus/oversampler.h"
#include "pedal_dsp.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace frq {

using pedal::ftanh;

struct Controls
{
    float drive = 3, output = 5, mix = 5, freq = 4, wave = 5, envAmount = 0, fmAmount = 0;
    int sync = 1;    // SYNC ON
    int effect = 1;
    int notes = 1;   // MIDI notes set FREQ (the 1 V/oct FREQ CV input with a MIDI-to-CV converter)
};

constexpr double kRail = 3.5;                     // TL074 on +-5 V
constexpr double kOscV = 2.5;                     // the waveshaper's +-2.5 V
constexpr double kEnvOct = 8.0;                   // ENV AMOUNT 10: up to 8 octaves (manual)
constexpr double kEnvIn = 680.0 / (4.7e3 + 680.0) / pedal::k2Vt; // R81 / R80 into U11-A: its tanh's scale, per volt
constexpr double kFmOct = 4.0;                    // FM AMOUNT 10 at U11-B's saturation (an estimate)
constexpr double kFmIn = 680.0 / (47e3 + 680.0) / pedal::k2Vt;   // R79 / R78 into U11-B
constexpr double kVcaIn = 680.0 / (47e3 + 680.0) / pedal::k2Vt;  // R93 / R92 into U10-A
constexpr double kVcaOffset = 0.164;              // R140 / R139 from -5 V into U9-B
constexpr double kVcaGate = 0.5;                  // the gate through R133 1M against R73 100k
constexpr double kVcaScale = 0.344;               // the VCO's level against the dry at full mix (calibrated: a 1 V input, either alone, alike)
constexpr double kGateOpen = 0.05, kGateClose = 0.035; // U6-D's threshold (P8 trim) and its hysteresis (R142): estimates
constexpr double kDryLimit = 1.3;                 // U1-D's diodes, in DRIVE OUT volts

inline double driveGain(double knob) { return 1 + (470 + 50e3 * pedal::audioTaper(pedal::clamp(knob, 0.0, 10.0) / 10.0)) / 2.2e3; }
inline double outputGain(double knob) { const double x = pedal::clamp(knob, 0.0, 10.0) / 5.0; return x * x; } // unity at mid
inline double freqHz(double knob) { return 25.0 * std::exp2(6.0 * pedal::clamp(knob, 0.0, 10.0) / 10.0); }     // 25 Hz - 1.6 kHz

// The waveshaper at phase p (0..1, the ramp's reset at 0) for WAVE w (0..1): triangle -> sawtooth -> square -> pulse.
struct Shape
{
    double tri = 0, saw = 0, sq = 0, width = 0.5;
    void set(double w)
    {
        w = pedal::clamp(w, 0.0, 1.0);
        tri = saw = sq = 0;
        width = 0.5;
        if (w < 1.0 / 3) { const double a = 3 * w; tri = 1 - a; saw = a; }
        else if (w < 2.0 / 3) { const double a = 3 * w - 1; saw = 1 - a; sq = a; }
        else { const double a = 3 * w - 2; sq = 1; width = 0.5 - 0.42 * a; }
    }
    double operator()(double p) const
    {
        return tri * (1 - 4 * std::fabs(p - 0.5)) + saw * (1 - 2 * p) + sq * (p < width ? 1.0 : -1.0);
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
        up_.prepare(hostRate, os_, 20000);
        down_.prepare(hostRate, os_, 20000);
        inLp_.set(3200, fs_);
        envLp_.set(1 / (2 * M_PI * 0.047), fs_);   // R10 / C10
        vcaLp_.set(1 / (2 * M_PI * 2.2e-3), fs_);  // R3 / C50
        fmHp_.set(72, fs_);
        oscHp_.set(8.8, fs_);
        outLp_.set(1061, fs_);                     // R9 / C6
        // U3-C: Sallen-Key, equal C, gain 2: f0 271 Hz, Q 0.96
        {
            const double f0 = 1 / (2 * M_PI * std::sqrt(12e3 * 13e3) * 47e-9), Q = std::sqrt(12e3 * 13e3) / (12e3 + 13e3 - 12e3);
            const double w = 2 * fs_ * std::tan(M_PI * f0 / fs_), K = w / (2 * fs_), a0 = 1 + K / Q + K * K;
            sk_.n = 1;
            sk_.b0[0] = K * K / a0; sk_.b1[0] = 2 * K * K / a0; sk_.b2[0] = K * K / a0;
            sk_.a1[0] = 2 * (K * K - 1) / a0; sk_.a2[0] = (1 - K / Q + K * K) / a0;
        }
        attack_ = 1 - std::exp(-1 / (0.0002 * fs_));
        smooth_ = 1 - std::exp(-1 / (0.010 * fs_));
        fade_ = 1 - std::exp(-1 / (0.004 * fs_));
        clearState();
        settle();
    }

    void clearState()
    {
        up_.reset();
        down_.reset();
        inLp_.reset(); envLp_.reset(); vcaLp_.reset(); fmHp_.reset(); oscHp_.reset(); outLp_.reset();
        sk_.reset();
        env_ = 0;
        gate_ = false;
        phase_ = 0;
        pending_ = 0;
        syncPrev_ = 0;
        armed_ = true;
    }

    void settle()
    {
        gEff_ = c.effect ? 1 : 0;
        gDrive_ = driveGain(c.drive);
        gOut_ = outputGain(c.output);
        gMix_ = c.mix / 10.0;
        wave_ = c.wave / 10.0;
        pitch_ = basePitch();
    }

    // A MIDI note sets the VCO's frequency (until FREQ moves).
    void note(int n) { if (c.notes && n >= 0 && n < 128) noteOct_ = std::log2(440.0 * std::exp2((n - 69) / 12.0) / 25.0); }
    void cancelNote() { noteOct_ = -100; }

    void process(const float* inL, const float* inR, float* outL, float* outR, int n)
    {
        if (!c.effect && gEff_ < 1e-4)
        {
            if (!asleep_) { asleep_ = true; clearState(); }
            if (outL != inL) std::memcpy(outL, inL, sizeof(float) * n);
            if (outR != inR) std::memcpy(outR, inR, sizeof(float) * n);
            gEff_ = 0;
            return;
        }
        asleep_ = false;
        double up[8], y[8];
        for (int i = 0; i < n; ++i)
        {
            up_.up(0.5 * ((double)inL[i] + inR[i]) * pedal::kVolts, up);
            for (int k = 0; k < os_; ++k) y[k] = tick(up[k]);
            const double o = down_.down(y) / pedal::kVolts, e = gEff_;
            outL[i] = (float)(e * o + (1 - e) * inL[i]);
            outR[i] = (float)(e * o + (1 - e) * inR[i]);
        }
    }

    // for tests
    double vcoHz() const { return hz_; }
    double envelope() const { return env_; }
    bool gateOpen() const { return gate_; }
    bool asleep() const { return asleep_; }
    long syncs() const { return syncs_; }

private:
    double basePitch() const { return noteOct_ > -50 ? noteOct_ : 6.0 * pedal::clamp((double)c.freq, 0.0, 10.0) / 10.0; }

    // a step of height d at distance t (0..1 samples) before the current sample: the 2-point polyBLEP, the sample before it
    // (pending_, not yet output) and the current one
    void blep(double d, double t, double& now)
    {
        pending_ += 0.5 * d * t * t;
        now += 0.5 * d * (2 * t - t * t - 1);
    }

    double tick(double x)
    {
        gEff_ += ((c.effect ? 1.0 : 0.0) - gEff_) * fade_;
        gDrive_ += (driveGain(c.drive) - gDrive_) * smooth_;
        gOut_ += (outputGain(c.output) - gOut_) * smooth_;
        gMix_ += (c.mix / 10.0 - gMix_) * smooth_;
        wave_ += (c.wave / 10.0 - wave_) * smooth_;
        pitch_ += (basePitch() - pitch_) * smooth_;

        // DRIVE
        const double d = pedal::rail(gDrive_ * 0.5 * inLp_.process(x), kRail);

        // the envelope follower: a full-wave peak detector, its release fast while D7 conducts and slow below
        const double rect = std::fabs(d);
        if (rect > env_) env_ += (rect - env_) * attack_;
        else
        {
            const double i = env_ > 0.73 ? (env_ - 0.6) / 470e3 + 0.6 / 2.67e6 : env_ / 2.67e6;
            env_ = std::max(0.0, env_ - i / 47e-9 * T_);
        }
        const double envCv = envLp_.process(env_);
        if (gate_ ? env_ < kGateClose : env_ > kGateOpen) gate_ = !gate_;
        const double vcaCtl = std::max(0.0, vcaLp_.process(env_) + kVcaOffset - (gate_ ? 0.0 : kVcaGate));

        // the VCO's pitch: FREQ, the envelope through U11-A, FM through U11-B and C34
        const double envOct = kEnvOct * c.envAmount / 10.0 * ftanh(envCv * kEnvIn);
        const double fmOct = kFmOct * c.fmAmount / 10.0 * ftanh(fmHp_.process(d) * kFmIn);
        hz_ = pedal::clamp(25.0 * std::exp2(pitch_ + envOct + fmOct), 0.5, 20000.0);
        const double inc = std::min(hz_ * T_, 0.45);

        // sync: the limiter, the 271 Hz low-pass, the comparator; a rising crossing at a fraction of this sample
        const double s = sk_.run(0.6 * ftanh(6900 * d / 0.6));
        double tSync = -1;
        if (armed_ && s > 1e-3 && syncPrev_ <= 1e-3)
        {
            tSync = pedal::clamp((1e-3 - syncPrev_) / (s - syncPrev_), 0.0, 1.0); // where in (prev, now] it crossed
            armed_ = false;
            ++syncs_;
        }
        else if (!armed_ && s < -1e-3) armed_ = true;
        syncPrev_ = s;
        if (!c.sync) tSync = -1;

        // the core: the ramp, its resets (the top, a sync pulse) and the pulse's falling edge, each band-limited
        Shape sh;
        sh.set(wave_);
        double now = 0, t = 0, p = phase_;
        for (int guard = 0; guard < 4; ++guard)
        {
            const double tWrap = t + (1 - p) / inc;
            const double tEdge = (sh.sq > 0 && p < sh.width) ? t + (sh.width - p) / inc : 2.0;
            const double tS = tSync > t ? tSync : 2.0;
            const double te = std::min(std::min(tWrap, tEdge), tS);
            if (te >= 1.0) break;
            const double pe = p + (te - t) * inc;
            if (te == tEdge && tEdge < tWrap && tEdge < tS)
            {
                blep(-2.0 * sh.sq, 1.0 - te, now);
                p = sh.width + 1e-12;
            }
            else
            {
                const double before = sh(std::min(pe, 1.0 - 1e-12)), after = sh(0.0);
                blep(after - before, 1.0 - te, now);
                p = 0;
                if (te == tS) tSync = -1;
            }
            t = te;
        }
        p += (1.0 - t) * inc;
        if (p >= 1) p -= std::floor(p);
        phase_ = p;
        now += sh(p);
        const double osc = oscHp_.process(pending_) * kOscV; // (one sample late: the BLEP's second point)
        pending_ = now;

        // the VCO's VCA, the dry's limiter, the mix VCAs, the output node, OUTPUT LEVEL
        const double vco = kVcaScale * vcaCtl * ftanh(osc * kVcaIn) / kVcaIn;
        const double dry = kDryLimit * ftanh(d / kDryLimit);
        const double sum = outLp_.process((1 - gMix_) * dry + gMix_ * vco);
        return pedal::rail(sum * gOut_, kRail);
    }

    double hostRate_ = 48000, fs_ = 96000, T_ = 1 / 96000.0;
    int os_ = 2;
    rat::Oversampler up_, down_;
    pedal::OnePoleLP inLp_, envLp_, vcaLp_, outLp_;
    pedal::OnePoleHP fmHp_, oscHp_;
    pedal::Biquads sk_;
    double attack_ = 0, smooth_ = 0, fade_ = 0;
    double env_ = 0, hz_ = 100, phase_ = 0, pending_ = 0, syncPrev_ = 0;
    double gEff_ = 1, gDrive_ = 1, gOut_ = 1, gMix_ = 0.5, wave_ = 0.5, pitch_ = 2.4, noteOct_ = -100;
    bool gate_ = false, armed_ = true, asleep_ = false;
    long syncs_ = 0;
};

} // namespace frq
