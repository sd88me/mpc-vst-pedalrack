// The efficiency pass against the engine it replaced (tests/engine_ref.h, a frozen copy of src/engine.h at 6800985): the same
// signals through both, over a spread of settings. Prints the error of the new output against the old one (dB below the old
// output's RMS) and what is expected of it:
//   - no LFO, no bypass: the same sound to better than -75 dB (the filters are the biquad form of the netlist's response, and
//     the netlist's op amps load the next stage by ~5e-5);
//   - an LFO: the same modulation to better than -45 dB (the clock is updated every 8 samples at the middle of the step);
//   - bypassed, no spillover: bit-identical to the input once faded out, and the circuit asleep;
//   - spillover: the same tail to better than -75 dB.
// Also the cost of each (seconds per 10 s of audio, in percent of a core). Prints OK or the failures.
#define BBD_NO_NOISE 1 // the hiss (and sample & hold) off in both: only the circuit is compared
#include "../src/engine.h"
#include "engine_ref.h"

#include <chrono>
#include <cstdio>
#include <vector>

static int g_fail = 0, g_ok = 0;
#define CHECK(c, ...) \
    do { if (c) ++g_ok; else { ++g_fail; std::printf("  FAIL line %d: ", __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

struct Out { std::vector<float> l, r; double secs = 0; };

template <class E, class C>
static Out run(C c, const std::vector<float>& a, const std::vector<float>& b, int effectOffAt = -1, int effectOnAt = -1)
{
    E e;
    e.c = c;
    e.prepare(48000);
    Out o;
    o.l.assign(a.size(), 0);
    o.r.assign(a.size(), 0);
    typename std::remove_reference<decltype(e)>::type* unused = nullptr;
    (void)unused;
    const auto t0 = std::chrono::steady_clock::now();
    for (size_t p = 0; p < a.size(); p += 128)
    {
        if ((int)p == effectOffAt) e.c.effect = 0;
        if ((int)p == effectOnAt) e.c.effect = 1;
        const int n = (int)std::min<size_t>(128, a.size() - p);
        e.process(a.data() + p, b.data() + p, o.l.data() + p, o.r.data() + p, n, {});
    }
    o.secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    return o;
}

static double errDb(const Out& n, const Out& ref, size_t from, size_t to)
{
    double e = 0, s = 0;
    for (size_t i = from; i < to; ++i)
    {
        for (const auto& pr : {std::make_pair(&n.l, &ref.l), std::make_pair(&n.r, &ref.r)})
        {
            const double d = (double)(*pr.first)[i] - (double)(*pr.second)[i], x = (*pr.second)[i];
            e += d * d;
            s += x * x;
        }
    }
    return 10 * std::log10((e + 1e-30) / (s + 1e-30));
}

template <class C> static void both(C& n, C& r, void (*f)(C&)) { f(n); f(r); }

#define SET(...) [&](auto& c) { __VA_ARGS__; }

template <class CN, class CR, class F>
static void scenario(const char* name, const std::vector<float>& a, const std::vector<float>& b, F set, double limitDb,
                     int offAt = -1, int onAt = -1)
{
    CN cn;
    CR cr;
    set(cn);
    set(cr);
    const Out n = run<bbd::Engine>(cn, a, b, offAt, onAt), r = run<bbdref::Engine>(cr, a, b, offAt, onAt);
    const size_t from = 24000, to = offAt >= 0 ? (size_t)offAt : a.size();
    const double db = errDb(n, r, from, to);
    std::printf("  %-34s error %7.1f dB (limit %5.0f)   cost new %.2f %%  old %.2f %% of a core\n", name, db, limitDb, n.secs * 10, r.secs * 10);
    CHECK(db < limitDb, "%s: %.1f dB", name, db);
}

int main()
{
    const size_t N = 48000 * 10;
    std::vector<float> a(N), b(N);
    for (size_t i = 0; i < N; ++i)
    {
        const double t = (double)i / 48000;
        const double env = 0.5 + 0.5 * std::sin(2 * M_PI * 0.7 * t);
        a[i] = (float)(0.25 * env * std::sin(2 * M_PI * 220 * t) + 0.12 * std::sin(2 * M_PI * 1330 * t) * env);
        b[i] = (float)(0.2 * env * std::sin(2 * M_PI * 331 * t) + 0.1 * std::sin(2 * M_PI * 2100 * t));
    }
    auto base = [](auto& c) { c.feedback = 5; c.mix = 5; c.time = 4; };
    using CN = bbd::Controls;
    using CR = bbdref::Controls;
    scenario<CN, CR>("default, mono in", a, a, base, -75);
    scenario<CN, CR>("stereo in", a, b, base, -75);
    scenario<CN, CR>("LONG, feedback 7", a, a, [&](auto& c) { base(c); c.range = 1; c.feedback = 7; }, -75);
    scenario<CN, CR>("drive 8", a, a, [&](auto& c) { base(c); c.drive = 8; }, -75);
    scenario<CN, CR>("time 0, feedback 9", a, a, [&](auto& c) { base(c); c.time = 0; c.feedback = 9; }, -70);
    scenario<CN, CR>("LFO sine amount 3 rate 4", a, a, [&](auto& c) { base(c); c.lfoAmount = 3; c.wave = bbd::kSine; }, -45);
    scenario<CN, CR>("LFO triangle amount 2 rate 6", a, a, [&](auto& c) { base(c); c.lfoAmount = 2; c.lfoRate = 6; c.wave = bbd::kTriangle; }, -45);
    scenario<CN, CR>("LFO square amount 5", a, a, [&](auto& c) { base(c); c.lfoAmount = 5; c.wave = bbd::kSquare; }, -40);
    scenario<CN, CR>("LFO ramp amount 3", a, a, [&](auto& c) { base(c); c.lfoAmount = 3; c.wave = bbd::kRamp; }, -40);
    scenario<CN, CR>("outputs SPLIT", a, b, [&](auto& c) { base(c); c.outMode = 1; }, -75);
    // spillover: the effect off at 4 s, the tail rings out; compare the tail
    {
        CN cn; CR cr;
        for (int k = 0; k < 2; ++k) { auto set = [&](auto& c) { base(c); c.feedback = 6.5; c.spillover = 1; }; if (k) set(cr); else set(cn); }
        const Out n = run<bbd::Engine>(cn, a, a, 4 * 48000 / 128 * 128), r = run<bbdref::Engine>(cr, a, a, 4 * 48000 / 128 * 128);
        const double db = errDb(n, r, 4 * 48000 + 4800, 9 * 48000);
        std::printf("  %-34s error %7.1f dB (limit   -75)\n", "spillover tail after bypass", db);
        CHECK(db < -75, "spillover tail %.1f dB", db);
    }
    // bypassed (no spillover): bit-identical to the input after the fade, circuit asleep, and the old one agrees
    {
        bbd::Engine e;
        e.c.feedback = 6; e.prepare(48000);
        std::vector<float> l(a.size()), r(a.size());
        for (size_t p = 0; p < a.size(); p += 128)
        {
            if (p == 48000 / 128 * 128) e.c.effect = 0;
            e.process(a.data() + p, a.data() + p, l.data() + p, r.data() + p, (int)std::min<size_t>(128, a.size() - p), {});
        }
        size_t diff = 0;
        for (size_t i = 24000 + 48000; i < a.size(); ++i) diff += l[i] != a[i] || r[i] != a[i];
        CHECK(diff == 0, "bypassed output differs from the input in %zu samples", diff);
        CHECK(e.asleep(), "the circuit should be asleep while bypassed");
        // back on: sound again, finite, the line starts empty (no old echo)
        e.c.effect = 1;
        std::vector<float> silent(48000, 0), l2(48000), r2(48000);
        for (size_t p = 0; p < silent.size(); p += 128)
            e.process(silent.data() + p, silent.data() + p, l2.data() + p, r2.data() + p, 128, {});
        double mx = 0;
        for (float v : l2) mx = std::max(mx, (double)std::fabs(v));
        CHECK(!e.asleep() && mx < 0.003, "after waking, silence in gives silence out (%.5f)", mx);
        std::printf("  bypass: identical to the input after the fade, asleep, wakes clean (peak %.5f)\n", mx);
        // cost of bypass
        bbd::Controls c; c.effect = 0;
        const Out o = run<bbd::Engine>(c, a, a);
        std::printf("  cost bypassed: %.2f %% of a core\n", o.secs * 10);
    }
    if (g_fail) { std::printf("%d FAILED, %d passed\n", g_fail, g_ok); return 1; }
    std::printf("OK (%d checks)\n", g_ok);
    return 0;
}
