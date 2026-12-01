// MRF-105's circuit and animation alone, against the manual and the schematic: the eight filters' centres (the manual's
// legend: 200 Hz ... 3.4 kHz) from the parts, SHIFT's ~30 %, the broadband level with every slider up, the patterns as the
// manual draws them (Upward Staircase opens the filters in turn, the Rhythmicon's rows at their own lengths), ENVELOPE's
// shapes, RATE / TAP / SYNC, STEREO odd / even, the bypass, no NaN, the cost. Prints OK or the failures.
#include "engine.h"

#include <chrono>
#include <cstdio>
#include <vector>

static int g_fail = 0, g_ok = 0;
#define CHECK(c, ...) \
    do { if (c) ++g_ok; else { ++g_fail; std::printf("  FAIL line %d: ", __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)
static const double FS = 48000;

static void render(mrf::Engine& e, const std::vector<float>& in, std::vector<float>& l, std::vector<float>& r, pedal::HostTime ht = {})
{
    l.assign(in.size(), 0);
    r.assign(in.size(), 0);
    for (size_t p = 0; p < in.size(); p += 128)
    {
        const int n = (int)std::min<size_t>(128, in.size() - p);
        e.process(in.data() + p, in.data() + p, l.data() + p, r.data() + p, n, ht);
        if (ht.valid) ht.ppq += n / FS * ht.bpm / 60.0;
    }
}
static double rms(const std::vector<float>& v, size_t a, size_t b) { double s = 0; for (size_t i = a; i < b; ++i) s += (double)v[i] * v[i]; return std::sqrt(s / (double)(b - a)); }
static std::vector<float> sine(double hz, double amp, double secs) { std::vector<float> v((size_t)(secs * FS)); for (size_t i = 0; i < v.size(); ++i) v[i] = (float)(amp * std::sin(2 * M_PI * hz * i / FS)); return v; }

int main()
{
    static const double legend[8] = {200, 300, 450, 675, 1000, 1500, 2200, 3400};
    std::printf("  centres from the parts:");
    for (int k = 0; k < 8; ++k)
    {
        const double f = mrf::centreHz(k, 0);
        std::printf(" %.0f", f);
        CHECK(std::fabs(std::log2(f / legend[k])) < 0.12, "filter %d at %.0f Hz (legend %.0f)", k + 1, f, legend[k]);
    }
    const double shift = mrf::centreHz(0, 1) / mrf::centreHz(0, 0);
    std::printf(" Hz; SHIFT at full duty x%.2f\n", shift);
    CHECK(shift > 1.2 && shift < 1.45, "shift %.2f", shift);
    // a filter alone peaks at its centre: the 675 Hz slider only
    {
        mrf::Engine e;
        e.c.pattern = 0;
        for (int k = 0; k < 8; ++k) e.c.slider[k] = k == 3 ? 10 : 0;
        e.prepare(FS);
        std::vector<float> l, r;
        double best = 0, bf = 0;
        for (double f = 400; f < 1100; f *= 1.02)
        {
            mrf::Engine g = e;
            render(g, sine(f, 0.05, 0.3), l, r);
            const double v = rms(l, 7200, 14400);
            if (v > best) { best = v; bf = f; }
        }
        std::printf("  the 675 Hz filter alone peaks at %.0f Hz\n", bf);
        CHECK(std::fabs(std::log2(bf / mrf::centreHz(3, 0))) < 0.04, "peak at %.0f", bf);
    }
    // all sliders up, no animation: about unity broadband (pink-ish noise level in vs out)
    {
        mrf::Engine e;
        e.c.pattern = 0;
        e.prepare(FS);
        std::vector<float> in((size_t)FS), l, r;
        pedal::Noise nz;
        double lp = 0;
        for (auto& v : in) { lp += (nz.uniform() * 0.1 - lp) * 0.05; v = (float)(lp * 4); }
        render(e, in, l, r);
        const double g = 20 * std::log10(rms(l, 12000, in.size()) / rms(in, 12000, in.size()));
        std::printf("  all sliders up, no animation: %+.1f dB broadband\n", g);
        CHECK(std::fabs(g) < 3, "broadband level %.1f", g);
    }
    // Upward Staircase at 10 steps/s: filter k's envelope peaks on step k
    {
        mrf::Engine e;
        e.c.pattern = 1;
        e.c.rate = 10 * std::log(40.0) / std::log(100.0); // 10 steps/s
        e.c.envelope = 0;
        e.prepare(FS);
        std::vector<float> z(16, 0.0f), l(16), r(16); // short blocks: ENVELOPE 0's peaks last about a millisecond
        int order[8], seen = 0;
        double last[8] = {0};
        for (int b = 0; b < 3000 && seen < 8; ++b)
        {
            e.process(z.data(), z.data(), l.data(), r.data(), 16, {});
            for (int k = 0; k < 8; ++k)
            {
                if (e.envelope(k) > 0.9 && last[k] <= 0.9 && seen < 8) order[seen++] = k;
                last[k] = e.envelope(k);
            }
        }
        bool up = seen == 8;
        for (int i = 1; i < seen; ++i) up = up && order[i] == (order[i - 1] + 1) % 8;
        CHECK(std::fabs(e.steps() - 10) < 0.01, "10 steps/s (%g)", e.steps());
        CHECK(up, "Upward Staircase opens the filters in turn (%d seen)", seen);
    }
    // the Rhythmicon (A12): the 200 Hz row fires every step, the 3.4 kHz row every 8th
    {
        mrf::Engine e;
        e.c.pattern = 11;
        e.c.rate = 10 * std::log(40.0) / std::log(100.0);
        e.c.envelope = 0;
        e.prepare(FS);
        std::vector<float> z(64, 0.0f), l(64), r(64);
        int hits[8] = {0};
        double last[8] = {0};
        for (int b = 0; b < (int)(FS * 3.2 / 64); ++b)
        {
            e.process(z.data(), z.data(), l.data(), r.data(), 64, {});
            for (int k = 0; k < 8; ++k) { if (e.envelope(k) > 0.9 && last[k] <= 0.9) ++hits[k]; last[k] = e.envelope(k); }
        }
        std::printf("  Rhythmicon, 32 steps: hits per filter %d %d %d %d %d %d %d %d\n", hits[0], hits[1], hits[2], hits[3], hits[4], hits[5], hits[6], hits[7]);
        CHECK(hits[0] >= 30 && hits[7] >= 3 && hits[7] <= 5 && hits[1] >= 15 && hits[1] <= 17, "rhythmicon rows");
    }
    // ENVELOPE: 0 shorter than 2, 5 symmetric, 8 attack longer than decay
    {
        double a0, d0, a2, d2, a5, d5, a8, d8;
        mrf::envelopeShape(0, a0, d0); mrf::envelopeShape(2, a2, d2); mrf::envelopeShape(5, a5, d5); mrf::envelopeShape(8, a8, d8);
        CHECK(d0 < d2 && a0 < 0.05 && std::fabs(a5 - d5) < 1e-9 && a8 > 5 * d8, "envelope shapes");
    }
    // TAP: three taps 0.5 s apart -> 4 steps/s; SYNC 1/16 at 120 BPM -> 8 steps/s
    {
        mrf::Engine e;
        e.prepare(FS);
        std::vector<float> z(24000, 0.0f), l, r;
        for (int t = 0; t < 3; ++t) { e.tap(); render(e, z, l, r); }
        std::vector<float> s(128, 0.0f);
        render(e, s, l, r);
        CHECK(std::fabs(e.steps() - 4) < 0.05, "tapped steps %g", e.steps());
        mrf::Engine f;
        f.c.sync = 1;
        f.c.div = 2;
        f.prepare(FS);
        pedal::HostTime ht;
        ht.valid = ht.playing = true;
        ht.bpm = 120;
        render(f, std::vector<float>(48000, 0.0f), l, r, ht);
        CHECK(std::fabs(f.steps() - 8) < 1e-9 && f.step() >= 7 && f.step() <= 8, "sync 1/16 at 120: %g steps/s, step %ld after 1 s", f.steps(), f.step());
    }
    // STEREO: the 200 Hz filter (odd) on the left only
    {
        mrf::Engine e;
        e.c.pattern = 0;
        e.c.stereo = 1;
        for (int k = 0; k < 8; ++k) e.c.slider[k] = k == 0 ? 10 : 0;
        e.prepare(FS);
        std::vector<float> l, r;
        render(e, sine(mrf::centreHz(0, 0), 0.05, 0.5), l, r);
        CHECK(rms(l, 12000, 24000) > 0.02 && rms(r, 12000, 24000) < 1e-4, "stereo odd/even %.4f %.6f", rms(l, 12000, 24000), rms(r, 12000, 24000));
    }
    // bypass: clean and asleep
    {
        mrf::Engine e;
        e.c.effect = 0;
        e.prepare(FS);
        const auto in = sine(440, 0.3, 1.0);
        std::vector<float> l, r;
        render(e, in, l, r);
        size_t diff = 0;
        for (size_t i = in.size() / 2; i < in.size(); ++i) diff += l[i] != in[i];
        CHECK(diff == 0 && e.asleep(), "bypass identical (%zu) and asleep", diff);
    }
    // extremes and the cost
    {
        mrf::Engine e;
        e.c.drive = 10; e.c.output = 10; e.c.bank = 1; e.c.pattern = 5; e.c.rate = 10; e.c.envelope = 6; e.c.stereo = 1;
        e.prepare(FS);
        const auto in = sine(110, 1.0, 10.0);
        std::vector<float> l, r;
        const auto t0 = std::chrono::steady_clock::now();
        render(e, in, l, r);
        const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        bool fin = true;
        double pk = 0;
        for (float v : l) { fin = fin && std::isfinite(v); pk = std::max(pk, (double)std::fabs(v)); }
        CHECK(fin && pk < 8, "extremes finite %d peak %.2f", fin, pk);
        std::printf("  cost, BANK B (filters refreshed by the LFO), stereo: %.2f %% of a core (x86)\n", secs * 10);
    }
    if (g_fail) { std::printf("%d FAILED, %d passed\n", g_fail, g_ok); return 1; }
    std::printf("OK (%d checks)\n", g_ok);
    return 0;
}
