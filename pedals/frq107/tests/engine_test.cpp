// FRQ-107's circuit alone (src/engine.h): FREQ's range (25 Hz - 1.6 kHz), the free-running pitch heard at the output, hard
// sync (the output repeats at the input's period; the 271 Hz low-pass keeps the sync on the fundamental when the 2nd
// harmonic is strong), the envelope gate (quiet input, silent VCO), ENV AMOUNT and FM moving the pitch, MIDI notes, the
// waveforms stay finite, BYPASS, the cost. Prints OK or the failures.
#include "engine.h"

#include <chrono>
#include <cstdio>
#include <vector>

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { ++fails; std::printf("FAIL %s:%d: ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

static const double kRate = 48000;

static frq::Engine* make(frq::Controls c)
{
    auto* e = new frq::Engine();
    e->c = c;
    e->prepare(kRate);
    return e;
}

static void render(frq::Engine& e, const std::vector<float>& x, std::vector<float>& y)
{
    y.assign(x.size(), 0);
    std::vector<float> r(x.size());
    for (size_t p = 0; p < x.size(); p += 256)
    {
        const int n = (int)std::min<size_t>(256, x.size() - p);
        e.process(x.data() + p, x.data() + p, y.data() + p, r.data() + p, n);
    }
}

static std::vector<float> tone(double hz, double sec, float a, double h2 = 0)
{
    std::vector<float> x((size_t)(sec * kRate));
    for (size_t i = 0; i < x.size(); ++i)
        x[i] = a * (float)(std::sin(2 * M_PI * hz * i / kRate) + h2 * std::sin(2 * M_PI * 2 * hz * i / kRate + 0.7));
    return x;
}

static double rms(const std::vector<float>& y, size_t a, size_t b)
{
    double s = 0;
    for (size_t i = a; i < b; ++i) s += (double)y[i] * y[i];
    return std::sqrt(s / (double)(b - a));
}

// the output's fundamental from its rising zero crossings over the second half
static double pitchOf(const std::vector<float>& y)
{
    double first = -1, last = -1;
    int n = 0;
    for (size_t i = y.size() / 2 + 1; i < y.size(); ++i)
        if (y[i - 1] <= 0 && y[i] > 0)
        {
            const double t = (double)(i - 1) + y[i - 1] / (y[i - 1] - y[i]);
            if (first < 0) first = t;
            last = t;
            ++n;
        }
    return n > 1 ? (n - 1) * kRate / (last - first) : 0;
}

// how alike the output is with itself one input period later (1 = periodic at the input's period)
static double periodicity(const std::vector<float>& y, int period)
{
    double a = 0, b = 0, ab = 0;
    for (size_t i = y.size() / 2; i + period < y.size(); ++i) { a += y[i] * y[i]; b += y[i + period] * y[i + period]; ab += y[i] * y[i + period]; }
    return ab / std::sqrt(a * b + 1e-30);
}

static void freqRange()
{
    frq::Controls c;
    c.sync = 0;
    for (float f : {0.f, 5.f, 10.f})
    {
        c.freq = f;
        frq::Engine* e = make(c);
        std::vector<float> y;
        render(*e, tone(50, 0.1, 0.2f), y);
        std::printf("  FREQ %g: VCO %.1f Hz (manual: 25 Hz - 1.6 kHz)\n", f, e->vcoHz());
        CHECK(std::fabs(e->vcoHz() / frq::freqHz(f) - 1) < 0.01, "FREQ %g: %g", f, e->vcoHz());
        delete e;
    }
    // heard at the output: a triangle at FREQ 4 (132 Hz), MIX 10, a quiet 40 Hz input to open the gate (no FM)
    c.freq = 4;
    c.wave = 0;
    c.mix = 10;
    frq::Engine* e = make(c);
    std::vector<float> y;
    render(*e, tone(40, 1.0, 0.3f), y);
    const double heard = pitchOf(y);
    std::printf("  free-running triangle at FREQ 4: %.1f Hz heard (%.1f expected)\n", heard, frq::freqHz(4));
    CHECK(std::fabs(heard / frq::freqHz(4) - 1) < 0.02, "heard %g", heard);
    delete e;
}

static void sync()
{
    // a 120 Hz input with a strong 2nd harmonic; the VCO at 437 Hz (no simple ratio)
    frq::Controls c;
    c.wave = 4;
    c.mix = 10;
    c.freq = (float)(10.0 * std::log2(437.0 / 25.0) / 6.0);
    const auto x = tone(120, 1.0, 0.3f, 0.8);
    double per[2];
    long syncs = 0;
    for (int s = 0; s < 2; ++s)
    {
        c.sync = s;
        frq::Engine* e = make(c);
        std::vector<float> y;
        render(*e, x, y);
        per[s] = periodicity(y, 400);
        if (s) syncs = e->syncs();
        delete e;
    }
    std::printf("  sync: periodicity at the input's period %.3f (off %.3f); %ld sync pulses in 1 s of 120 Hz + 2nd harmonic\n", per[1], per[0], syncs);
    CHECK(per[1] > 0.98 && per[0] < 0.9, "SYNC locks the VCO to the input's period");
    CHECK(syncs >= 117 && syncs <= 121, "one pulse a cycle of the fundamental (%ld)", syncs);
}

static void gateAndEnvelope()
{
    frq::Controls c;
    c.mix = 10;
    c.sync = 0;
    frq::Engine* e = make(c);
    std::vector<float> y, x = tone(110, 0.5, 0.4f);
    x.resize(x.size() + (size_t)(0.6 * kRate), 0.0f);
    render(*e, x, y);
    const double during = rms(y, 6000, 24000), after = rms(y, y.size() - 4800, y.size());
    std::printf("  VCO while playing %.3f, 0.5 s after the input stops %.2g; gate %s\n", during, after, e->gateOpen() ? "open" : "shut");
    CHECK(during > 0.05 && after < 1e-3 && !e->gateOpen(), "the VCO follows the input's level and the gate shuts it");
    delete e;
    // ENV AMOUNT raises the pitch with the input's level
    double hz[2];
    for (int k = 0; k < 2; ++k)
    {
        c.envAmount = k ? 6.0f : 0.0f;
        c.freq = 2;
        e = make(c);
        render(*e, tone(110, 0.3, 0.4f), y);
        hz[k] = e->vcoHz();
        delete e;
    }
    std::printf("  ENV AMOUNT 0 / 6 while playing: %.0f / %.0f Hz\n", hz[0], hz[1]);
    CHECK(hz[1] > 4 * hz[0], "the envelope sweeps the VCO up");
    // FM: the pitch moves with the input
    c.envAmount = 0;
    c.fmAmount = 10;
    e = make(c);
    double lo = 1e9, hi = 0;
    const auto xf = tone(110, 0.3, 0.4f);
    std::vector<float> yo(64), ro(64);
    for (size_t p = 0; p + 64 <= xf.size(); p += 64)
    {
        e->process(xf.data() + p, xf.data() + p, yo.data(), ro.data(), 64);
        if (p > xf.size() / 2) { lo = std::min(lo, e->vcoHz()); hi = std::max(hi, e->vcoHz()); }
    }
    std::printf("  FM AMOUNT 10: the VCO swings %.0f - %.0f Hz\n", lo, hi);
    CHECK(hi > 1.5 * lo, "FM moves the pitch");
    delete e;
}

static void notesWavesBypass()
{
    frq::Controls c;
    c.sync = 0;
    frq::Engine* e = make(c);
    e->note(69);
    std::vector<float> y;
    render(*e, tone(40, 0.2, 0.2f), y);
    CHECK(std::fabs(e->vcoHz() - 440) < 1, "MIDI A4: %g Hz", e->vcoHz());
    delete e;
    bool ok = true;
    for (float w : {0.f, 2.f, 4.f, 6.f, 8.f, 10.f})
        for (int s = 0; s < 2; ++s)
        {
            c.wave = w;
            c.sync = s;
            c.freq = 10;
            c.fmAmount = 10;
            c.envAmount = 10;
            c.drive = 10;
            c.mix = 10;
            e = make(c);
            render(*e, tone(97, 0.3, 0.9f), y);
            for (float v : y) ok = ok && std::isfinite(v) && std::fabs(v) < 4;
            delete e;
        }
    CHECK(ok, "every waveform, sync, full drive / env / FM: finite and bounded");
    c = frq::Controls();
    c.effect = 0;
    e = make(c);
    const auto x = tone(300, 0.3, 0.5f);
    render(*e, x, y);
    bool exact = true;
    for (size_t i = 2000; i < x.size(); ++i) exact = exact && y[i] == x[i];
    CHECK(exact && e->asleep(), "bypass is the input, bit for bit");
    delete e;
}

static void cost()
{
    frq::Controls c;
    c.fmAmount = 3;
    c.envAmount = 3;
    frq::Engine* e = make(c);
    const auto x = tone(110, 2.0, 0.3f);
    std::vector<float> y;
    const auto t0 = std::chrono::steady_clock::now();
    render(*e, x, y);
    std::printf("  cost: %.2f %% of a core\n", 100 * std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() / 2.0);
    delete e;
}

int main()
{
    freqRange();
    sync();
    gateAndEnvelope();
    notesWavesBypass();
    cost();
    std::printf(fails ? "engine_test: %d FAILED\n" : "engine_test: OK\n", fails);
    return fails ? 1 : 0;
}
