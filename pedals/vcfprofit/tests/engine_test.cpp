// VCF-PROFIT's circuit side alone (src/engine.h): CUTOFF moves the low-pass corner, RESONANCE peaks it and self-oscillates near the top on both
// REVs, the MODEs pass what they should, ENV AMOUNT and the LFO move the cutoff, MIX 0 is the dry input, everything stays finite with a hot
// input, BYPASS is bit-exact, MONO, the cost. Prints OK or the failures.
#include "engine.h"

#include <chrono>
#include <cstdio>
#include <vector>

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { ++fails; std::printf("FAIL %s:%d: ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

static const double kRate = 48000;

static std::vector<float> sine(double hz, double sec, float amp)
{
    std::vector<float> x((size_t)(sec * kRate));
    for (size_t i = 0; i < x.size(); ++i) x[i] = amp * (float)std::sin(2 * M_PI * hz * i / kRate);
    return x;
}
static void render(vp::Engine& e, const std::vector<float>& l, const std::vector<float>& r, std::vector<float>& ol, std::vector<float>& orr)
{
    ol.assign(l.size(), 0); orr.assign(l.size(), 0);
    for (size_t p = 0; p < l.size(); p += 256)
    {
        const int n = (int)std::min<size_t>(256, l.size() - p);
        e.process(l.data() + p, r.data() + p, ol.data() + p, orr.data() + p, n);
    }
}
static double rms(const std::vector<float>& y, size_t a, size_t b) { double s = 0; for (size_t i = a; i < b; ++i) s += (double)y[i] * y[i]; return std::sqrt(s / double(b - a)); }
static vp::Engine* make(vp::Controls c) { auto* e = new vp::Engine(); e->c = c; e->prepare(kRate); return e; }
// the gain at hz with these controls (a quiet sine)
static double gain(vp::Controls c, double hz)
{
    auto* e = make(c);
    const auto x = sine(hz, 0.4, 0.05f);
    std::vector<float> l, r;
    render(*e, x, x, l, r);
    delete e;
    return 20 * std::log10(rms(l, l.size() / 2, l.size()) / rms(x, x.size() / 2, x.size()) + 1e-12);
}

static void response()
{
    for (int rev = 0; rev < 2; ++rev)
    {
        vp::Controls c; c.rev = rev; c.cutoff = 5;   // 632 Hz
        const double lo = gain(c, 100), hi = gain(c, 5000);
        c.resonance = rev ? 4.f : 8.f;   // REV 3 oscillates from about 6
        const double peak = gain(c, vp::cutoffHz(5)), flat = gain(c, 100);
        std::printf("  REV %s, CUTOFF 632 Hz: 100 Hz %+.1f dB, 5 kHz %+.1f dB; RES 8 / 4: at the cutoff %+.1f dB, 100 Hz %+.1f dB\n", rev ? "3" : "1/2", lo, hi, peak, flat);
        CHECK(std::fabs(lo) < 1.5 && hi < -30, "REV %d low-pass", rev);
        CHECK(peak > flat + 6, "REV %d resonance peaks", rev);
        // self-oscillation: RES 10, silence in, a tone out (seeded by a click)
        c.resonance = 10;
        auto* e = make(c);
        std::vector<float> x(48000, 0.0f), l, r;
        x[10] = 0.5f;
        render(*e, x, x, l, r);
        const double osc = rms(l, 24000, 48000);
        bool ok = true;
        for (float v : l) ok = ok && std::isfinite(v) && std::fabs(v) < 2.1;
        std::printf("  REV %s RES 10: %.3f rms with no input\n", rev ? "3" : "1/2", osc);
        CHECK(osc > 0.01 && ok, "REV %d self-oscillates, bounded", rev);
        delete e;
    }
    // MODEs: HP 24 passes 5 kHz and stops 100 Hz; BP stops both ends
    vp::Controls c; c.cutoff = 5; c.mode = 4;
    const double hpLo = gain(c, 60), hpHi = gain(c, 8000);
    c.mode = 2;
    const double bpLo = gain(c, 60), bpMid = gain(c, vp::cutoffHz(5)), bpHi = gain(c, 8000);
    std::printf("  HP 24: 60 Hz %+.1f, 8 kHz %+.1f dB; BP: 60 Hz %+.1f, cutoff %+.1f, 8 kHz %+.1f dB\n", hpLo, hpHi, bpLo, bpMid, bpHi);
    CHECK(hpHi > hpLo + 30, "HP 24");
    CHECK(bpMid > bpLo + 10 && bpMid > bpHi + 10, "BP");
}

static void modulation()
{
    // ENV AMOUNT 10 opens the filter with a loud input; the LFO swings the cutoff
    vp::Controls c; c.cutoff = 3;
    auto* e = make(c);
    const auto x = sine(2000, 0.4, 0.5f);
    std::vector<float> l, r;
    render(*e, x, x, l, r);
    const double closed = rms(l, l.size() / 2, l.size());
    delete e;
    c.envAmount = 10;
    e = make(c);
    render(*e, x, x, l, r);
    const double open = rms(l, l.size() / 2, l.size());
    delete e;
    std::printf("  ENV AMOUNT 10, 2 kHz at -6 dBFS: %.4f against %.4f\n", open, closed);
    CHECK(open > 3 * closed, "the envelope opens the filter");
    c = vp::Controls(); c.lfoRate = 8; c.lfoDepth = 10;
    e = make(c);
    double lo = 1e9, hi = 0;
    std::vector<float> s(64, 0.0f), o1(64), o2(64);
    for (int b = 0; b < 2000; ++b) { e->process(s.data(), s.data(), o1.data(), o2.data(), 64); lo = std::min(lo, e->unit.cutoffNow()); hi = std::max(hi, e->unit.cutoffNow()); }
    std::printf("  LFO depth 4 oct: cutoff %.0f - %.0f Hz\n", lo, hi);
    CHECK(hi > 8 * lo, "the LFO swings the cutoff");
    delete e;
}

static void mixBypassMono()
{
    vp::Controls c; c.mix = 0; c.cutoff = 0;
    auto* e = make(c);
    const auto x = sine(3000, 0.3, 0.3f);
    std::vector<float> l, r;
    render(*e, x, x, l, r);
    std::printf("  MIX 0: %.3f of the input (the dry path)\n", rms(l, 4000, l.size()) / rms(x, 4000, x.size()));
    CHECK(std::fabs(rms(l, 4000, l.size()) / rms(x, 4000, x.size()) - 1) < 0.02, "MIX 0 is the input");
    delete e;
    c = vp::Controls(); c.effect = 0;
    e = make(c);
    render(*e, x, x, l, r);
    bool exact = true;
    for (size_t i = 0; i < x.size(); ++i) exact = exact && l[i] == x[i];
    CHECK(exact && e->asleep(), "bypass is the input, bit for bit");
    delete e;
    c = vp::Controls(); c.mono = 1;
    e = make(c);
    std::vector<float> z(x.size(), 0.0f);
    render(*e, x, z, l, r);
    bool same = rms(l, 0, l.size()) > 1e-3;
    for (size_t i = 0; i < l.size(); ++i) same = same && l[i] == r[i];
    CHECK(same, "MONO: one circuit on both sides");
    delete e;
    // a hot input at every corner stays finite
    for (int rev = 0; rev < 2; ++rev)
        for (int q = 0; q < 2; ++q)
        {
            c = vp::Controls(); c.rev = rev; c.quality = q; c.resonance = 10; c.cutoff = 10; c.input = 24; c.envAmount = 10; c.lfoDepth = 10;
            e = make(c);
            render(*e, sine(97, 0.3, 1.0f), sine(97, 0.3, 1.0f), l, r);
            bool ok = true;
            for (float v : l) ok = ok && std::isfinite(v) && std::fabs(v) < 4;
            CHECK(ok, "REV %d quality %d finite at the corners", rev, q);
            delete e;
        }
}

static void cost()
{
    for (int q = 0; q < 2; ++q)
    {
        vp::Controls c; c.quality = q; c.resonance = 5;
        auto* e = make(c);
        const auto x = sine(110, 2.0, 0.3f);
        std::vector<float> l, r;
        const auto t0 = std::chrono::steady_clock::now();
        render(*e, x, x, l, r);
        std::printf("  cost %s stereo: %.1f %% of a core\n", q ? "x1" : "x2", 100 * std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() / 2.0);
        delete e;
    }
}

int main()
{
    response();
    modulation();
    mixBypassMono();
    cost();
    std::printf(fails ? "engine_test: %d FAILED\n" : "engine_test: OK\n", fails);
    return fails ? 1 : 0;
}
