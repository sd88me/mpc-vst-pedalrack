// Offline checks of the circuit model alone (tests/run.sh): echo times on both ranges against the clock law, the dry path
// at unity, the wet path's level and bandwidth, feedback sustain / self-oscillation staying bounded, LFO and RANGE pitch
// shifts, bypass and spillover, sample rates, and the CPU cost per second of audio. Prints OK or the failures.
#include "engine.h"

#include <chrono>
#include <cstdio>
#include <vector>

static int g_fail = 0, g_ok = 0;
#define CHECK(c, ...) \
    do { if (c) ++g_ok; else { ++g_fail; std::printf("  FAIL line %d: ", __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

using bbd::Engine;

static void run(Engine& e, const std::vector<float>& in, std::vector<float>& l, std::vector<float>& r, int block = 128)
{
    l.assign(in.size(), 0);
    r.assign(in.size(), 0);
    bbd::HostTime ht;
    for (size_t p = 0; p < in.size(); p += (size_t)block)
    {
        const int n = (int)std::min<size_t>((size_t)block, in.size() - p);
        e.process(in.data() + p, in.data() + p, l.data() + p, r.data() + p, n, ht);
    }
}

static double rms(const std::vector<float>& x, size_t a, size_t b)
{
    double s = 0;
    b = std::min(b, x.size());
    for (size_t i = a; i < b; ++i) s += (double)x[i] * x[i];
    return b > a ? std::sqrt(s / (double)(b - a)) : 0;
}

static bool finite(const std::vector<float>& x, float lim = 8)
{
    for (float v : x) if (!std::isfinite(v) || std::fabs(v) > lim) return false;
    return true;
}

// The time of the wet path's first echo of a click: the peak of the output after the dry click.
static double echoTime(Engine& e, double fs)
{
    std::vector<float> in((size_t)(fs * 2.0), 0), l, r;
    for (int i = 0; i < 48; ++i) in[(size_t)(fs * 0.1) + (size_t)i] = 0.5f * std::sin(M_PI * i / 48.0); // a 1 ms bump
    run(e, in, l, r);
    size_t best = 0;
    double peak = 0;
    for (size_t i = (size_t)(fs * 0.115); i < l.size(); ++i)
        if (std::fabs(l[i]) > peak) peak = std::fabs(l[i]), best = i;
    return (double)best / fs - 0.1 - 0.5e-3;
}

static Engine* fresh(double fs, bbd::Controls c)
{
    Engine* e = new Engine();
    e->c = c;
    e->prepare(fs);
    return e;
}

int main(int argc, char** argv)
{
    const double fs = 48000;
    bbd::Controls base;
    base.mix = 10; // wet only for the timing checks
    base.feedback = 0;

    // ---- echo times on both ranges and the knob's law
    for (int range = 0; range < 2; ++range)
        for (double knob : {0.0, 3.0, 5.0, 8.0, 10.0})
        {
            bbd::Controls c = base;
            c.range = range;
            c.time = (float)knob;
            Engine* e = fresh(fs, c);
            const double want = bbd::panelTime(knob) * (range ? 2 : 1), got = echoTime(*e, fs);
            CHECK(std::fabs(got - want) < 0.03 * want + 0.002, "range %d time %.0f: echo at %.1f ms, want %.1f", range, knob, got * 1e3, want * 1e3);
            delete e;
        }

    // ---- dry path at the defaults (mix 0): unity, clean
    {
        bbd::Controls c;
        c.mix = 0;
        Engine* e = fresh(fs, c);
        std::vector<float> in((size_t)fs, 0), l, r;
        for (size_t i = 0; i < in.size(); ++i) in[i] = 0.5f * (float)std::sin(2 * M_PI * 440 * (double)i / fs);
        run(*e, in, l, r);
        const double g = rms(l, (size_t)(fs * 0.5), in.size()) / rms(in, (size_t)(fs * 0.5), in.size());
        CHECK(std::fabs(20 * std::log10(g)) < 0.5, "dry gain at the defaults %.2f dB", 20 * std::log10(g));
        delete e;
    }

    // ---- wet level and bandwidth, SHORT brighter than LONG
    double bw[2] = {0, 0};
    for (int range = 0; range < 2; ++range)
    {
        double g1k = 0;
        for (double hz : {200.0, 1000.0, 2500.0, 5000.0})
        {
            bbd::Controls c = base;
            c.range = range;
            c.time = 2;
            Engine* e = fresh(fs, c);
            std::vector<float> in((size_t)(fs * 1.5), 0), l, r;
            for (size_t i = 0; i < in.size(); ++i) in[i] = 0.3f * (float)std::sin(2 * M_PI * hz * (double)i / fs);
            run(*e, in, l, r);
            const double g = rms(l, (size_t)(fs * 0.8), in.size()) / rms(in, (size_t)(fs * 0.8), in.size());
            std::printf("  range %s %5.0f Hz: wet %+.1f dB\n", range ? "LONG " : "SHORT", hz, 20 * std::log10(g));
            if (hz == 1000) g1k = g;
            if (hz == 200) CHECK(std::fabs(20 * std::log10(g)) < 2.0, "wet gain at 200 Hz %.1f dB", 20 * std::log10(g));
            if (hz == 2500) bw[range] = g / g1k;
            delete e;
        }
    }
    CHECK(bw[0] > bw[1] * 1.5, "SHORT should pass more treble than LONG (%.2f vs %.2f at 2.5 kHz)", bw[0], bw[1]);

    // ---- feedback: decays at 5, sustains near 8, oscillates but stays bounded at 10
    double last[3];
    int k = 0;
    for (double fb : {5.0, 8.0, 10.0})
    {
        bbd::Controls c = base;
        c.feedback = (float)fb;
        c.time = 2;
        Engine* e = fresh(fs, c);
        std::vector<float> in((size_t)(fs * 6), 0), l, r;
        for (size_t i = 0; i < (size_t)(fs * 0.05); ++i) in[i] = 0.4f * (float)std::sin(2 * M_PI * 330 * (double)i / fs);
        run(*e, in, l, r);
        last[k++] = rms(l, (size_t)(fs * 5), in.size());
        CHECK(finite(l), "feedback %.0f: output not finite or out of range", fb);
        std::printf("  feedback %.0f: level after 5 s %.4f\n", fb, last[k - 1]);
        delete e;
    }
    CHECK(last[0] < 0.003, "feedback 5 should die away (%.4f)", last[0]);
    CHECK(last[2] > 0.05 && last[2] < 4, "feedback 10 should self-oscillate and stay bounded (%.4f)", last[2]);

    // ---- RANGE flip: the line's contents drop an octave (the clock halves)
    {
        bbd::Controls c = base;
        c.time = 6;
        Engine* e = fresh(fs, c);
        double hz0 = e->clockHz();
        e->c.range = 1;
        std::vector<float> in(4800, 0), l, r;
        run(*e, in, l, r);
        CHECK(std::fabs(e->clockHz() / hz0 - 0.5) < 0.01, "LONG should halve the clock (%.0f -> %.0f Hz)", hz0, e->clockHz());
        delete e;
    }

    // ---- bypass: the input untouched; spillover: the tail rings on
    for (int spill = 0; spill < 2; ++spill)
    {
        bbd::Controls c;
        c.feedback = 6;
        c.time = 3;
        c.spillover = spill;
        Engine* e = fresh(fs, c);
        std::vector<float> in((size_t)fs, 0), l, r;
        for (size_t i = 0; i < 2400; ++i) in[i] = 0.4f * (float)std::sin(2 * M_PI * 500 * (double)i / fs);
        run(*e, std::vector<float>(in.begin(), in.begin() + 4800), l, r);
        e->c.effect = 0;
        std::vector<float> silent((size_t)fs, 0);
        run(*e, silent, l, r);
        const double tail = rms(l, 2400, l.size());
        if (spill) CHECK(tail > 0.005, "spillover should ring on after bypass (%.4f)", tail);
        else CHECK(tail < 0.0005, "normal bypass should cut the tail (%.5f)", tail);
        delete e;
    }

    // ---- other rates
    for (double rate : {44100.0, 88200.0, 96000.0})
    {
        bbd::Controls c = base;
        c.time = 4;
        Engine* e = fresh(rate, c);
        const double want = bbd::panelTime(4), got = echoTime(*e, rate);
        CHECK(std::fabs(got - want) < 0.03 * want + 0.002, "%.0f Hz: echo at %.1f ms, want %.1f", rate, got * 1e3, want * 1e3);
        delete e;
    }

    // ---- LFO square at depth 5: the clock jumps by an octave
    {
        bbd::Controls c = base;
        c.wave = bbd::kSquare;
        c.lfoAmount = 5;
        c.lfoRate = 3;
        c.time = 5;
        Engine* e = fresh(fs, c);
        std::vector<float> in((size_t)(fs * 0.01), 0), l, r;
        double lo = 1e9, hi = 0;
        for (int i = 0; i < 400; ++i)
        {
            run(*e, in, l, r);
            lo = std::min(lo, e->clockHz());
            hi = std::max(hi, e->clockHz());
        }
        CHECK(std::fabs(hi / lo - 2.0) < 0.1, "square LFO at 5: clock ratio %.2f, want an octave", hi / lo);
        delete e;
    }

    // ---- CPU: seconds of audio per second, the worst case (LFO, feedback, drive)
    {
        bbd::Controls c;
        c.drive = 6;
        c.feedback = 7;
        c.lfoAmount = 4;
        c.time = 0;
        Engine* e = fresh(fs, c);
        std::vector<float> in((size_t)(fs * 10)), l, r;
        for (size_t i = 0; i < in.size(); ++i) in[i] = 0.3f * (float)std::sin(2 * M_PI * 220 * (double)i / fs);
        const auto t0 = std::chrono::steady_clock::now();
        run(*e, in, l, r);
        const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        std::printf("  CPU: %.2f %% of one core (x86, this build)\n", 100 * s / 10.0);
        CHECK(finite(l), "worst case not finite");
        delete e;
    }

    if (argc > 1) // write a demo render: guitar-ish plucks through a preset-like setting
    {
        bbd::Controls c;
        c.time = 5; c.feedback = 6; c.mix = 5; c.lfoAmount = 1.5f; c.lfoRate = 3; c.wave = bbd::kTriangle;
        Engine* e = fresh(fs, c);
        std::vector<float> in((size_t)(fs * 8), 0), l, r;
        for (int n = 0; n < 6; ++n)
        {
            const double hz = 196 * std::pow(2.0, (n % 3) * 4 / 12.0);
            for (size_t i = 0; i < (size_t)(fs * 0.4); ++i)
                in[(size_t)(n * fs * 0.6) + i] += 0.4f * (float)(std::exp(-6.0 * (double)i / fs) * std::sin(2 * M_PI * hz * (double)i / fs));
        }
        run(*e, in, l, r);
        FILE* f = std::fopen(argv[1], "wb");
        std::fwrite(l.data(), 4, l.size(), f);
        std::fclose(f);
        delete e;
    }

    if (g_fail) { std::printf("%d FAILED, %d passed\n", g_fail, g_ok); return 1; }
    std::printf("OK (%d checks)\n", g_ok);
    return 0;
}
