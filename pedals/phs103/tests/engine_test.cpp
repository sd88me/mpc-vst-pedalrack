// PHS-103's circuit alone, against the manual: the 6-stage response's three notches (the middle one at SWEEP's frequency,
// about two octaves apart), 12-STAGE's six, AUX the opposite of AUDIO, RESONANCE raising the peaks, SWEEP's six octaves, the
// LFO's ranges (LO 0.01-2.5 Hz, HI 1-250 Hz) and SYNC, the bypass (clean, the circuit asleep), no NaN, the cost.
#include "engine.h"

#include <chrono>
#include <cstdio>
#include <vector>

static int g_fail = 0, g_ok = 0;
#define CHECK(c, ...) \
    do { if (c) ++g_ok; else { ++g_fail; std::printf("  FAIL line %d: ", __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)
static const double FS = 48000;

// The gain (dB) at hz, small signal, LFO off: AUDIO (aux = false) or AUX.
static double gainAt(double hz, double sweep, int twelve, double res, bool aux)
{
    phs::Engine e;
    e.c.amount = 0;
    e.c.sweep = (float)sweep;
    e.c.twelve = twelve;
    e.c.resonance = (float)res;
    e.c.outputs = aux ? phs::kAux : phs::kAudio;
    e.prepare(FS);
    const size_t N = (size_t)(0.6 * FS);
    std::vector<float> in(N), l(N), r(N);
    for (size_t i = 0; i < N; ++i) in[i] = (float)(0.01 * std::sin(2 * M_PI * hz * i / FS));
    for (size_t p = 0; p < N; p += 128) e.process(in.data() + p, in.data() + p, l.data() + p, r.data() + p, (int)std::min<size_t>(128, N - p), {});
    double a = 0, b = 0;
    for (size_t i = N / 2; i < N; ++i) { a += (double)l[i] * l[i]; b += (double)in[i] * in[i]; }
    return 10 * std::log10(a / b + 1e-30);
}

// The deepest dips of AUDIO between lo and hi (log sweep), as frequencies.
static std::vector<double> notches(double sweep, int twelve, double lo, double hi)
{
    std::vector<double> f, g;
    for (double x = lo; x <= hi; x *= 1.03) { f.push_back(x); g.push_back(gainAt(x, sweep, twelve, 0, false)); }
    std::vector<double> out;
    for (size_t i = 1; i + 1 < g.size(); ++i)
        if (g[i] < g[i - 1] && g[i] <= g[i + 1] && g[i] < -15) out.push_back(f[i]);
    return out;
}

int main()
{
    const double fm = phs::sweepHz(5);
    const auto n6 = notches(5, 0, 100, 12000);
    std::printf("  6-STAGE, SWEEP 5 (%.0f Hz): notches at", fm);
    for (double f : n6) std::printf(" %.0f", f);
    std::printf(" Hz (ideal %.0f %.0f %.0f)\n", fm * std::tan(M_PI / 12), fm, fm * std::tan(5 * M_PI / 12));
    CHECK(n6.size() == 3, "three notches (%zu)", n6.size());
    if (n6.size() == 3)
    {
        CHECK(std::fabs(std::log2(n6[1] / fm)) < 0.08, "middle notch %.0f", n6[1]);
        CHECK(std::fabs(std::log2(n6[0] / (fm * std::tan(M_PI / 12)))) < 0.08 && std::fabs(std::log2(n6[2] / (fm * std::tan(5 * M_PI / 12)))) < 0.08, "outer notches");
    }
    const auto n12 = notches(5, 1, 60, 16000);
    std::printf("  12-STAGE: %zu notches\n", n12.size());
    CHECK(n12.size() == 6, "six notches (%zu)", n12.size());
    // AUX: a peak where AUDIO has its notch, and quiet at the ends
    const double audioMid = gainAt(fm, 5, 0, 0, false), auxMid = gainAt(fm, 5, 0, 0, true), auxLow = gainAt(30, 5, 0, 0, true);
    std::printf("  at the middle notch: AUDIO %.1f dB, AUX %.1f dB; AUX at 30 Hz %.1f dB\n", audioMid, auxMid, auxLow);
    CHECK(audioMid < -25 && auxMid > -1.5 && auxLow < -15, "AUX complementary");
    // RESONANCE raises the peaks (AUDIO at the peak between notches: phase 360 deg -> 0)
    const double pk = fm * std::tan(M_PI / 6); // a 6-stage peak (atan = 30 deg)
    const double p0 = gainAt(pk, 5, 0, 0, false), p10 = gainAt(pk, 5, 0, 10, false);
    std::printf("  a peak at %.0f Hz: RESONANCE 0 %+.1f dB, 10 %+.1f dB\n", pk, p0, p10);
    CHECK(std::fabs(p0) < 1 && p10 > 5, "resonance peaks");
    // SWEEP: six octaves
    CHECK(std::fabs(std::log2(phs::sweepHz(10) / phs::sweepHz(0)) - 6) < 1e-9, "six octaves");
    const auto ns = notches(2, 0, 30, 12000);
    CHECK(ns.size() >= 2 && std::fabs(std::log2(ns[ns.size() > 2 ? 1 : 0] / phs::sweepHz(2))) < 0.15, "SWEEP 2 moves the middle notch to %.0f Hz", phs::sweepHz(2));
    // the LFO's ranges and SYNC
    CHECK(std::fabs(phs::rateHz(0, 0) - 0.01) < 1e-9 && std::fabs(phs::rateHz(10, 0) - 2.5) < 1e-9 && std::fabs(phs::rateHz(0, 1) - 1) < 1e-9 && std::fabs(phs::rateHz(10, 1) - 250) < 1e-6, "LFO ranges");
    {
        phs::Engine e;
        e.c.lfoSync = 1;
        e.c.lfoDiv = 8; // 1/4
        e.prepare(FS);
        pedal::HostTime ht;
        ht.valid = ht.playing = true;
        ht.bpm = 120;
        std::vector<float> z(128, 0), l(128), r(128);
        e.process(z.data(), z.data(), l.data(), r.data(), 128, ht);
        CHECK(std::fabs(e.lfoHz() - 2.0) < 1e-9, "SYNC 1/4 at 120 BPM = 2 Hz (%g)", e.lfoHz());
    }
    // bypass: the clean input, asleep; back on, sound
    {
        phs::Engine e;
        e.c.resonance = 8;
        e.prepare(FS);
        std::vector<float> in((size_t)FS), l(in.size()), r(in.size());
        for (size_t i = 0; i < in.size(); ++i) in[i] = (float)(0.3 * std::sin(2 * M_PI * 440 * i / FS));
        e.c.effect = 0;
        for (size_t p = 0; p < in.size(); p += 128) e.process(in.data() + p, in.data() + p, l.data() + p, r.data() + p, 128, {});
        size_t diff = 0;
        for (size_t i = in.size() / 2; i < in.size(); ++i) diff += l[i] != in[i];
        CHECK(diff == 0 && e.asleep(), "bypass bit-identical and asleep (%zu differ)", diff);
        e.c.effect = 1;
        for (size_t p = 0; p < in.size(); p += 128) e.process(in.data() + p, in.data() + p, l.data() + p, r.data() + p, 128, {});
        CHECK(!e.asleep(), "wakes");
    }
    // extremes, the cost (12 stages, stereo, HI 250 Hz, everything up)
    {
        phs::Engine e;
        e.c.drive = 10; e.c.resonance = 10; e.c.amount = 10; e.c.rate = 10; e.c.hi = 1; e.c.twelve = 1; e.c.outputs = phs::kStereo; e.c.output = 10;
        e.prepare(FS);
        std::vector<float> in((size_t)(10 * FS)), l(in.size()), r(in.size());
        for (size_t i = 0; i < in.size(); ++i) in[i] = (float)(std::sin(2 * M_PI * 110 * i / FS) + 0.3 * std::sin(2 * M_PI * 2000 * i / FS));
        const auto t0 = std::chrono::steady_clock::now();
        for (size_t p = 0; p < in.size(); p += 128) e.process(in.data() + p, in.data() + p, l.data() + p, r.data() + p, 128, {});
        const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        bool fin = true;
        double pk = 0;
        for (float v : l) { fin = fin && std::isfinite(v); pk = std::max(pk, (double)std::fabs(v)); }
        CHECK(fin && pk < 16, "extremes (OUTPUT +12 dB) finite %d peak %.2f", fin, pk);
        std::printf("  cost, 12 stages stereo, everything up: %.2f %% of a core (x86)\n", secs * 10);
        phs::Engine d;
        d.prepare(FS);
        const auto t1 = std::chrono::steady_clock::now();
        for (size_t p = 0; p < in.size(); p += 128) d.process(in.data() + p, in.data() + p, l.data() + p, r.data() + p, 128, {});
        std::printf("  cost, defaults (6 stages, mono): %.2f %% of a core\n", std::chrono::duration<double>(std::chrono::steady_clock::now() - t1).count() * 10);
    }
    if (g_fail) { std::printf("%d FAILED, %d passed\n", g_fail, g_ok); return 1; }
    std::printf("OK (%d checks)\n", g_ok);
    return 0;
}
