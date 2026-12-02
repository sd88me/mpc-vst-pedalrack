// CFX-108's circuit alone (src/engine.h): the delay ranges (FLANGE 0.6-10 ms, CHORUS 5-50 ms) measured from an impulse, the
// comb's notches where the delay puts them and R OUT's complementary comb, FEEDBACK (silent at mid, ringing past four
// divisions either side, odd harmonics when negative), the LFO's rates, TAP, SYNC, MIDI notes, the multiplier, BYPASS,
// stability at the extremes, the cost. Prints OK or the failures.
#include "engine.h"

#include <chrono>
#include <cstdio>
#include <vector>

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { ++fails; std::printf("FAIL %s:%d: ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

static const double kRate = 48000;

static void render(cfx::Engine& e, const std::vector<float>& x, std::vector<float>& l, std::vector<float>& r, pedal::HostTime ht = {})
{
    l.assign(x.size(), 0);
    r.assign(x.size(), 0);
    for (size_t p = 0; p < x.size(); p += 256)
    {
        const int n = (int)std::min<size_t>(256, x.size() - p);
        e.process(x.data() + p, x.data() + p, l.data() + p, r.data() + p, n, ht);
        ht.ppq += n / kRate * ht.bpm / 60.0;
    }
}

static cfx::Engine* make(cfx::Controls c)
{
    auto* e = new cfx::Engine();
    e->c = c;
    e->prepare(kRate);
    return e;
}

static std::vector<float> sine(double hz, double sec, float a)
{
    std::vector<float> x((size_t)(sec * kRate));
    for (size_t i = 0; i < x.size(); ++i) x[i] = a * (float)std::sin(2 * M_PI * hz * i / kRate);
    return x;
}

static double rms(const std::vector<float>& y, size_t a, size_t b)
{
    double s = 0;
    for (size_t i = a; i < b; ++i) s += (double)y[i] * y[i];
    return std::sqrt(s / (b - a));
}

// the wet path's delay: the lag of the impulse response's peak (minus the filters' own, measured at the shortest setting)
static double impulseLag(cfx::Controls c)
{
    c.mix = 10;
    c.amount = 0;
    cfx::Engine* e = make(c);
    std::vector<float> x((size_t)(0.2 * kRate), 0.0f), l, r;
    x[100] = 0.5f;
    render(*e, x, l, r);
    size_t at = 0;
    for (size_t i = 0; i < l.size(); ++i) if (std::fabs(l[i]) > std::fabs(l[at])) at = i;
    delete e;
    return (double)(at - 100) / kRate;
}

static void ranges()
{
    cfx::Controls c;
    const double filt = 0.00028; // the two filters' group delay (6th-order Chebyshevs at 6.75 and 7.36 kHz): about 0.28 ms
    struct { int range; float time; double want; } t[] = {{0, 0, 0.6e-3}, {0, 10, 10e-3}, {1, 0, 5e-3}, {1, 10, 50e-3}};
    for (auto& k : t)
    {
        c.range = k.range;
        c.time = k.time;
        const double got = impulseLag(c) - filt;
        std::printf("  %s TIME %g: %.2f ms (manual %.1f)\n", k.range ? "CHORUS" : "FLANGE", k.time, 1e3 * got, 1e3 * k.want);
        CHECK(std::fabs(got / k.want - 1) < (k.want < 1e-3 ? 0.2 : 0.06), "delay %g ms for %g", 1e3 * got, 1e3 * k.want);
    }
}

static void comb()
{
    // FLANGE, 1 ms, MIX 5 (the wet 1.66 dB under the dry, as the schematic notes at U11-A, so the notches are not bottomless): L = dry + wet has its first notch at 500 Hz and a peak at 1 kHz; R = dry - wet the opposite
    cfx::Controls c;
    c.range = 0;
    c.amount = 0;
    c.mix = 5;
    cfx::Engine probe;
    probe.c = c;
    probe.prepare(kRate);
    // find TIME for 1 ms
    float lo = 0, hi = 10;
    for (int i = 0; i < 30; ++i)
    {
        const float mid = 0.5f * (lo + hi);
        probe.c.time = mid;
        probe.settle();
        (probe.delaySeconds() < 1e-3 - 0.00028 ? lo : hi) = mid; // the wet path in all: the BBD plus the filters
    }
    c.time = lo;
    double gl[2], gr[2];
    const double f[2] = {500, 1000};
    for (int k = 0; k < 2; ++k)
    {
        cfx::Engine* e = make(c);
        auto x = sine(f[k] * 1.0, 0.4, 0.2f);
        std::vector<float> l, r;
        render(*e, x, l, r);
        gl[k] = rms(l, l.size() / 2, l.size()) / rms(x, x.size() / 2, x.size());
        gr[k] = rms(r, r.size() / 2, r.size()) / rms(x, x.size() / 2, x.size());
        delete e;
    }
    std::printf("  comb at 1 ms: L 500 Hz %.1f dB, 1 kHz %.1f dB; R 500 Hz %.1f dB, 1 kHz %.1f dB\n", 20 * std::log10(gl[0]),
                20 * std::log10(gl[1]), 20 * std::log10(gr[0]), 20 * std::log10(gr[1]));
    CHECK(gl[0] < 0.4 * gl[1], "L: a notch at 500 Hz, a peak at 1 kHz");
    CHECK(gr[1] < 0.4 * gr[0], "R: the opposite comb");
}

static double ringAfter(float feedback, double* oddRatio = nullptr)
{
    cfx::Controls c;
    c.range = 0;
    c.time = 5;
    c.amount = 0;
    c.mix = 10;
    c.feedback = feedback;
    cfx::Engine* e = make(c);
    std::vector<float> x((size_t)(1.5 * kRate), 0.0f), l, r;
    for (int i = 0; i < 48; ++i) x[100 + i] = 0.3f;
    render(*e, x, l, r);
    const double tail = rms(l, l.size() - 12000, l.size());
    if (oddRatio)
    {
        // negative feedback: the comb's peaks at odd multiples of 1/(2d); positive: at multiples of 1/d
        const double d = e->delaySeconds();
        auto power = [&](double hz) {
            double re = 0, im = 0;
            for (size_t i = l.size() - 24000; i < l.size(); ++i) { re += l[i] * std::cos(2 * M_PI * hz * i / kRate); im += l[i] * std::sin(2 * M_PI * hz * i / kRate); }
            return re * re + im * im;
        };
        *oddRatio = power(0.5 / d) / (power(1.0 / d) + 1e-30);
    }
    delete e;
    return tail;
}

static void feedback()
{
    const double mid = ringAfter(5), below = ringAfter(8.6), above = ringAfter(9.4), neg = ringAfter(0.6);
    std::printf("  tail after 1.25 s: FEEDBACK 5 %.2g, 8.6 %.2g, 9.4 %.2g, 0.6 %.2g\n", mid, below, above, neg);
    CHECK(mid < 1e-3 && below < 1e-2, "no ringing at mid or under four divisions");
    CHECK(above > 0.05 && neg > 0.05, "self-oscillation past four divisions either side");
    double odd = 0, even = 0;
    ringAfter(9.4, &even);
    ringAfter(0.6, &odd);
    std::printf("  ringing at 1/(2d) over 1/d: positive %.3g, negative %.3g\n", even, odd);
    CHECK(odd > 10 && even < 0.1, "negative feedback rings an octave down (odd harmonics)");
    // the zeners hold the loop: bounded even at full drive and feedback
    cfx::Controls c;
    c.drive = 10;
    c.feedback = 10;
    c.range = 1;
    cfx::Engine* e = make(c);
    auto x = sine(220, 1.0, 0.9f);
    std::vector<float> l, r;
    render(*e, x, l, r);
    float pk = 0;
    bool ok = true;
    for (float v : l) { ok = ok && std::isfinite(v); pk = std::max(pk, std::fabs(v)); }
    std::printf("  full DRIVE and FEEDBACK: peak %.2f\n", pk);
    CHECK(ok && pk < 7, "bounded");
    delete e;
}

static void lfoTapSyncNotes()
{
    CHECK(std::fabs(cfx::lfoHz(0) - 0.05) < 1e-9 && std::fabs(cfx::lfoHz(10) - 50) < 1e-6, "LFO 0.05 - 50 Hz");
    cfx::Controls c;
    cfx::Engine* e = make(c);
    std::vector<float> blk((size_t)(0.5 * kRate), 0.0f), l, r;
    for (int i = 0; i < 3; ++i) { e->tap(); render(*e, blk, l, r); }
    std::printf("  three taps 0.5 s apart: %.3f Hz\n", e->lfoRateHz());
    CHECK(std::fabs(e->lfoRateHz() - 2.0) < 0.01, "TAP %.3f", e->lfoRateHz());
    e->cancelTap();
    pedal::HostTime ht;
    ht.valid = ht.playing = true;
    ht.bpm = 120;
    e->c.sync = 1;
    e->c.div = 8; // 1/4
    render(*e, blk, l, r, ht);
    CHECK(std::fabs(e->lfoRateHz() - 2.0) < 1e-9, "SYNC 1/4 at 120 = 2 Hz (%g)", e->lfoRateHz());
    delete e;
    // MIDI notes: A4 in FLANGE = 440 Hz's period folded into 0.6 - 10 ms = 2.27 ms; the multiplier doubles it per step
    c.range = 0;
    c.amount = 0;
    e = make(c);
    e->note(69);
    render(*e, blk, l, r);
    std::printf("  MIDI A4, FLANGE: %.3f ms\n", 1e3 * e->delaySeconds());
    CHECK(std::fabs(e->delaySeconds() - 1 / 440.0) < 2e-5, "note delay %g", e->delaySeconds());
    e->c.mult = 3;
    render(*e, blk, l, r);
    CHECK(std::fabs(e->delaySeconds() - 8 / 440.0) < 2e-4, "x8 %g", e->delaySeconds());
    delete e;
}

static void bypass()
{
    cfx::Controls c;
    c.effect = 0;
    cfx::Engine* e = make(c);
    auto x = sine(300, 0.3, 0.5f);
    std::vector<float> l, r;
    render(*e, x, l, r);
    bool exact = true;
    for (size_t i = 2000; i < x.size(); ++i) exact = exact && l[i] == x[i] && r[i] == x[i];
    CHECK(exact && e->asleep(), "bypass is the input, bit for bit, and the circuit rests");
    e->c.effect = 1;
    render(*e, x, l, r);
    CHECK(rms(l, l.size() / 2, l.size()) > 0.05 && !e->asleep(), "back on");
    delete e;
}

static void cost()
{
    for (int range = 0; range < 2; ++range)
    {
        cfx::Controls c;
        c.range = range;
        c.feedback = 7;
        c.amount = 5;
        cfx::Engine* e = make(c);
        auto x = sine(110, 2.0, 0.3f);
        std::vector<float> l, r;
        const auto t0 = std::chrono::steady_clock::now();
        render(*e, x, l, r);
        const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        std::printf("  cost %s: %.2f %% of a core\n", range ? "CHORUS" : "FLANGE", 100 * s / 2.0);
        delete e;
    }
}

int main()
{
    ranges();
    comb();
    feedback();
    lfoTapSyncNotes();
    bypass();
    cost();
    std::printf(fails ? "engine_test: %d FAILED\n" : "engine_test: OK\n", fails);
    return fails ? 1 : 0;
}
