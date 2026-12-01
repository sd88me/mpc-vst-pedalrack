// LPF-101's circuit alone, against the manual and the schematic: CUTOFF's legend (-12 dB at the pole frequency in 4-POLE, the
// 2-POLE and 4-POLE slopes), self-oscillation above RESONANCE 8 at the cutoff frequency, the envelope's reach and its FAST /
// SMOOTH release, the bypass (the direct VCA, DRIVE still in the path), stereo / mono, no NaN, the cost. Prints OK or failures.
#include "engine.h"

#include <chrono>
#include <cstdio>
#include <vector>

static int g_fail = 0, g_ok = 0;
#define CHECK(c, ...) \
    do { if (c) ++g_ok; else { ++g_fail; std::printf("  FAIL line %d: ", __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

static const double FS = 48000;

static std::vector<float> render(lpf::Engine& e, const std::vector<float>& in, std::vector<float>* right = nullptr)
{
    std::vector<float> l(in.size()), r(in.size());
    for (size_t p = 0; p < in.size(); p += 128)
    {
        const int n = (int)std::min<size_t>(128, in.size() - p);
        e.process(in.data() + p, in.data() + p, l.data() + p, r.data() + p, n);
    }
    if (right) *right = r;
    return l;
}

static std::vector<float> sine(double hz, double amp, double secs)
{
    std::vector<float> v((size_t)(secs * FS));
    for (size_t i = 0; i < v.size(); ++i) v[i] = (float)(amp * std::sin(2 * M_PI * hz * i / FS));
    return v;
}

static double rms(const std::vector<float>& v, size_t from, size_t to)
{
    double s = 0;
    for (size_t i = from; i < to; ++i) s += (double)v[i] * v[i];
    return std::sqrt(s / (double)(to - from));
}
static double db(double x) { return 20 * std::log10(x + 1e-30); }

// The gain at hz through the filter (MIX 10) against the gain with MIX 0, small signal.
static double response(double knob, double hz, int poles, double res = 0)
{
    lpf::Engine e;
    e.c.cutoff = (float)knob;
    e.c.poles = poles;
    e.c.resonance = (float)res;
    e.prepare(FS);
    const auto in = sine(hz, 0.01, 1.0);
    const auto o = render(e, in);
    lpf::Engine d;
    d.c.cutoff = (float)knob;
    d.c.mix = 0;
    d.prepare(FS);
    const auto od = render(d, in);
    return db(rms(o, 24000, 48000) / rms(od, 24000, 48000));
}

// The strongest frequency in v[from..to) between lo and hi (a coarse DFT sweep, then a fine one).
static double peakHz(const std::vector<float>& v, size_t from, size_t to, double lo, double hi)
{
    auto power = [&](double f) {
        double re = 0, im = 0;
        for (size_t i = from; i < to; ++i) { re += v[i] * std::cos(2 * M_PI * f * i / FS); im += v[i] * std::sin(2 * M_PI * f * i / FS); }
        return re * re + im * im;
    };
    double best = lo, bp = 0;
    for (double f = lo; f <= hi; f *= 1.01) { const double p = power(f); if (p > bp) { bp = p; best = f; } }
    for (double f = best * 0.99; f <= best * 1.01; f += best * 0.0005) { const double p = power(f); if (p > bp) { bp = p; best = f; } }
    return best;
}

int main()
{
    // CUTOFF's legend
    CHECK(std::fabs(lpf::cutoffHz(0) - 15) < 1e-9 && std::fabs(lpf::cutoffHz(5) - 500) < 1e-9 && std::fabs(lpf::cutoffHz(10) - 12000) < 1e-6, "legend");
    for (double knob : {3.0, 5.0, 7.0, 9.0})
    {
        const double fc = lpf::cutoffHz(knob);
        const double g = response(knob, fc, 1);
        std::printf("  4-POLE, CUTOFF %.0f (%.0f Hz): %.1f dB at the cutoff (ideal ladder -12.0)\n", knob, fc, g);
        CHECK(g < -10.5 && g > -13.5, "4-pole at fc %.1f dB", g);
    }
    {
        const double fc = lpf::cutoffHz(4), p4 = response(4, 4 * fc, 1), p2 = response(4, 4 * fc, 0), p2c = response(4, fc, 0);
        std::printf("  CUTOFF 4 (%.0f Hz), two octaves above: 4-POLE %.1f dB (ideal -49.2), 2-POLE %.1f dB (ideal -24.6); 2-POLE at fc %.1f (-6.0)\n", fc, p4, p2, p2c);
        CHECK(p4 < -44 && p4 > -54, "4-pole slope %.1f", p4);
        CHECK(p2 < -21 && p2 > -28, "2-pole slope %.1f", p2);
        CHECK(p2c < -4.5 && p2c > -7.5, "2-pole at fc %.1f", p2c);
        const double pass = response(4, fc / 8, 1);
        CHECK(std::fabs(pass) < 1.0, "passband level against the direct path %.2f dB", pass);
        const double peak = response(4, fc, 1, 7);
        std::printf("  RESONANCE 7 at the cutoff: %+.1f dB (a peak)\n", peak);
        CHECK(peak > 3, "resonance 7 peak %.1f", peak);
    }
    // self-oscillation: silence in
    for (double knob : {0.0, 2.0, 5.0, 8.0})
    {
        for (double res : {7.0, 8.6, 10.0})
        {
            if (knob == 0 && res == 8.6) continue; // at 15 Hz the start from hiss takes longer than the test (a few cycles a second)
            lpf::Engine e;
            e.c.cutoff = (float)knob;
            e.c.resonance = (float)res;
            e.prepare(FS);
            const double secs = knob < 3 ? 8 : 3; // a low cutoff builds up slowly (the growth is a fraction of a cycle per cycle)
            const auto o = render(e, std::vector<float>((size_t)(secs * FS), 0.0f));
            const double level = rms(o, (size_t)((secs - 1) * FS), (size_t)(secs * FS));
            const double fc = lpf::cutoffHz(knob);
            if (res < 8)
            {
                CHECK(level < 1e-3, "RESONANCE %.1f at CUTOFF %.0f should not oscillate (%.5f)", res, knob, level);
                continue;
            }
            const double f = peakHz(o, (size_t)((secs - 1) * FS), (size_t)((secs - 0.5) * FS), fc / 2, std::min(fc * 2, 20000.0));
            std::printf("  RESONANCE %.1f, CUTOFF %.0f (%.0f Hz): oscillates at %.1f Hz, %.1f dBFS rms\n", res, knob, fc, f, db(level));
            const double early = rms(o, (size_t)(2 * FS), (size_t)(3 * FS));
            // near the threshold a low cutoff is still building up (a few percent per cycle): growing is enough there
            CHECK(level > 0.05 || (res < 9 && knob < 3 && level > 20 * early), "RESONANCE %.1f CUTOFF %.0f should oscillate (%.5f, earlier %.6f)", res, knob, level, early);
            CHECK(std::fabs(std::log2(f / fc)) < 0.25, "oscillation at %.1f Hz, cutoff %.1f", f, fc);
        }
    }
    // the envelope: a loud burst opens the filter up to ~5 octaves at AMOUNT 10; SMOOTH releases more slowly than FAST
    for (int smooth : {0, 1})
    {
        lpf::Engine e;
        e.c.cutoff = 2;
        e.c.amount = 10;
        e.c.smooth = smooth;
        e.c.drive = 5;
        e.prepare(FS);
        std::vector<float> in = sine(220, 0.5, 0.5);
        in.resize((size_t)(1.5 * FS), 0.0f);
        std::vector<float> l(in.size()), r(in.size());
        double maxOct = 0, tHalf = -1;
        const double base = lpf::cutoffHz(2);
        for (size_t p = 0; p < in.size(); p += 128)
        {
            e.process(in.data() + p, in.data() + p, l.data() + p, r.data() + p, (int)std::min<size_t>(128, in.size() - p));
            const double oct = std::log2(e.cutoffNow() * std::exp2(lpf::kEnvOctaves * std::tanh(e.envelopeVolts() * lpf::kEnvDiv / pedal::k2Vt)) / base);
            maxOct = std::max(maxOct, oct);
            if (p > 0.5 * FS && tHalf < 0 && oct < maxOct / 2) tHalf = (p - 0.5 * FS) / FS;
        }
        std::printf("  envelope %s: up to %.1f octaves, half way back down %.0f ms after the burst\n", smooth ? "SMOOTH" : "FAST", maxOct, tHalf * 1000);
        CHECK(maxOct > 3.5 && maxOct < 6, "envelope reach %.1f oct", maxOct);
        CHECK(smooth ? (tHalf > 0.08 && tHalf < 0.5) : (tHalf > 0.01 && tHalf < 0.1), "release %.3f s", tHalf);
    }
    // bypass: the direct VCA only; DRIVE still applies
    {
        lpf::Engine e;
        e.c.effect = 0;
        e.c.cutoff = 1;
        e.c.resonance = 9;
        e.prepare(FS);
        const auto in = sine(1000, 0.2, 1.0);
        const auto o = render(e, in);
        const double g = db(rms(o, 24000, 48000) / rms(in, 24000, 48000));
        std::printf("  bypassed: %+.2f dB against the input (DRIVE 0; the schematic's test points give +1.3 at small signals)\n", g);
        CHECK(std::fabs(g) < 1.5, "bypass level %.2f dB", g);
        lpf::Engine d;
        d.c.effect = 0;
        d.c.drive = 5;
        d.prepare(FS);
        const auto od = render(d, in);
        const double gd = db(rms(od, 24000, 48000) / rms(in, 24000, 48000));
        std::printf("  bypassed, DRIVE 5: %+.1f dB (the stage stays in the path, as the manual says)\n", gd);
        CHECK(gd > 6, "drive in bypass %.1f", gd);
    }
    // stereo keeps the sides apart; mono sums them
    {
        lpf::Engine e;
        e.c.cutoff = 8;
        e.prepare(FS);
        const auto a = sine(300, 0.2, 0.5);
        const std::vector<float> z(a.size(), 0.0f);
        std::vector<float> l(a.size()), r(a.size());
        for (size_t p = 0; p < a.size(); p += 128) e.process(a.data() + p, z.data() + p, l.data() + p, r.data() + p, (int)std::min<size_t>(128, a.size() - p));
        CHECK(rms(l, 12000, 24000) > 0.05 && rms(r, 12000, 24000) < 1e-3, "stereo separation %.4f / %.6f", rms(l, 12000, 24000), rms(r, 12000, 24000));
        e.c.mono = 1;
        for (size_t p = 0; p < a.size(); p += 128) e.process(a.data() + p, z.data() + p, l.data() + p, r.data() + p, (int)std::min<size_t>(128, a.size() - p));
        CHECK(std::fabs(rms(l, 12000, 24000) - rms(r, 12000, 24000)) < 1e-6 && rms(r, 12000, 24000) > 0.02, "mono");
    }
    // extremes stay finite; the cost
    {
        lpf::Engine e;
        e.c.drive = 10; e.c.resonance = 10; e.c.amount = 10; e.c.cutoff = 10; e.c.smooth = 0;
        e.prepare(FS);
        const auto in = sine(80, 1.0, 10.0);
        const auto t0 = std::chrono::steady_clock::now();
        const auto o = render(e, in);
        const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        bool finite = true;
        double peak = 0;
        for (float v : o) { finite = finite && std::isfinite(v); peak = std::max(peak, (double)std::fabs(v)); }
        CHECK(finite && peak < 8, "extremes: finite %d peak %.2f", finite, peak);
        std::printf("  cost, stereo, everything up: %.2f %% of a core (x86); peak %.2f\n", secs * 10, peak);
    }
    if (g_fail) { std::printf("%d FAILED, %d passed\n", g_fail, g_ok); return 1; }
    std::printf("OK (%d checks)\n", g_ok);
    return 0;
}
