// DST-1's circuit side alone (src/engine.h): DIST adds gain and harmonics, TONE moves the balance of highs and lows, LEVEL is monotonic,
// every QUALITY is finite and bounded with a hot input, a control change reaches the circuit through the worker, BYPASS is bit-exact,
// MONO puts one circuit on both sides, the cost. Prints OK or the failures.
#include "engine.h"

#include <chrono>
#include <cstdio>
#include <thread>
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
static void render(dst::Engine& e, const std::vector<float>& l, const std::vector<float>& r, std::vector<float>& ol, std::vector<float>& orr)
{
    ol.assign(l.size(), 0); orr.assign(l.size(), 0);
    for (size_t p = 0; p < l.size(); p += 256)
    {
        const int n = (int)std::min<size_t>(256, l.size() - p);
        e.process(l.data() + p, r.data() + p, ol.data() + p, orr.data() + p, n);
    }
}
static double rms(const std::vector<float>& y, size_t a, size_t b) { double s = 0; for (size_t i = a; i < b; ++i) s += (double)y[i] * y[i]; return std::sqrt(s / double(b - a)); }
static double harmonic(const std::vector<float>& y, double f, int k)
{
    double re = 0, im = 0;
    const size_t a = y.size() / 2, n = (size_t)(std::floor((y.size() - a) * f / kRate) * kRate / f);
    for (size_t i = 0; i < n; ++i) { const double ph = 2 * M_PI * f * k * double(i) / kRate; re += y[a + i] * std::cos(ph); im += y[a + i] * std::sin(ph); }
    return 2 * std::sqrt(re * re + im * im) / double(n);
}
// the engine with these controls, settled (the circuit built for them)
static dst::Engine* make(dst::Controls c) { auto* e = new dst::Engine(); e->c = c; e->prepare(kRate); return e; }

static void controls()
{
    const auto x = sine(220, 0.5, 0.1f);
    std::vector<float> l, r;
    double h[2][4];
    for (int k = 0; k < 2; ++k)
    {
        dst::Controls c; c.dist = k ? 10.f : 0.f;
        auto* e = make(c);
        render(*e, x, x, l, r);
        for (int j = 1; j <= 3; ++j) h[k][j] = harmonic(l, 220, j);
        CHECK(std::isfinite(rms(l, 0, l.size())), "finite");
        delete e;
    }
    std::printf("  DIST 0: fundamental %.3f, 3rd %.1f %%; DIST 10: %.3f, 3rd %.1f %%\n", h[0][1], 100 * h[0][3] / h[0][1], h[1][1], 100 * h[1][3] / h[1][1]);
    CHECK(h[1][1] > h[0][1] * 1.2, "DIST raises the level");
    // TONE: 0 keeps the lows, 10 the highs (a 2.5 kHz tone against a 100 Hz one)
    double hi[2], lo[2];
    for (int k = 0; k < 2; ++k)
    {
        dst::Controls c; c.tone = k ? 10.f : 0.f; c.dist = 0;
        auto* e = make(c);
        render(*e, sine(2500, 0.3, 0.01f), sine(100, 0.3, 0.01f), l, r);
        hi[k] = rms(l, l.size() / 2, l.size()); lo[k] = rms(r, r.size() / 2, r.size());
        delete e;
    }
    std::printf("  TONE 0 / 10: 2.5 kHz %.4f / %.4f, 100 Hz %.4f / %.4f\n", hi[0], hi[1], lo[0], lo[1]);
    CHECK(hi[1] / lo[1] > 2 * hi[0] / lo[0], "TONE tilts toward the highs");
    // LEVEL monotonic
    double prev = 0;
    for (float lv : {2.f, 5.f, 8.f, 10.f})
    {
        dst::Controls c; c.level = lv;
        auto* e = make(c);
        render(*e, x, x, l, r);
        const double v = rms(l, l.size() / 2, l.size());
        CHECK(v > prev, "LEVEL %g louder (%g)", lv, v);
        prev = v;
        delete e;
    }
}

static void worker()
{
    // a change of DIST while playing reaches the circuit within a few blocks (the worker rebuilds it)
    dst::Controls c; c.dist = 0;
    auto* e = make(c);
    const auto x = sine(220, 0.2, 0.1f);
    std::vector<float> l, r;
    render(*e, x, x, l, r);
    const double before = rms(l, l.size() / 2, l.size());
    e->c.dist = 10;
    for (int i = 0; i < 20; ++i) { render(*e, x, x, l, r); std::this_thread::sleep_for(std::chrono::milliseconds(5)); }
    const double after = rms(l, l.size() / 2, l.size());
    std::printf("  DIST 0 -> 10 while playing: %.3f -> %.3f\n", before, after);
    CHECK(after > before * 1.2, "the worker's rebuild reaches the audio");
    // QUALITY change while playing, and every quality with a hot input: finite, bounded
    for (int q = 0; q < 3; ++q)
    {
        e->c.quality = q;
        for (int i = 0; i < 10; ++i) { render(*e, sine(97, 0.1, 2.0f), sine(97, 0.1, 2.0f), l, r); std::this_thread::sleep_for(std::chrono::milliseconds(5)); }
        bool ok = true;
        for (float v : l) ok = ok && std::isfinite(v) && std::fabs(v) < 8;
        CHECK(ok, "quality %d finite and bounded", q);
    }
    delete e;
}

static void bypassMono()
{
    dst::Controls c; c.effect = 0;
    auto* e = make(c);
    const auto x = sine(300, 0.2, 0.5f);
    std::vector<float> l, r;
    render(*e, x, x, l, r);
    bool exact = true;
    for (size_t i = 0; i < x.size(); ++i) exact = exact && l[i] == x[i] && r[i] == x[i];
    CHECK(exact && e->asleep(), "bypass is the input, bit for bit");
    delete e;
    c = dst::Controls(); c.mono = 1;
    e = make(c);
    std::vector<float> z(x.size(), 0.0f);
    render(*e, x, z, l, r);
    bool same = rms(l, 0, l.size()) > 1e-3;
    for (size_t i = 0; i < l.size(); ++i) same = same && l[i] == r[i];
    CHECK(same, "MONO: one circuit on both sides");
    delete e;
}

static void cost()
{
    for (int q = 0; q < 3; ++q)
    {
        dst::Controls c; c.quality = q;
        auto* e = make(c);
        const auto x = sine(110, 2.0, 0.3f);
        std::vector<float> l, r;
        const auto t0 = std::chrono::steady_clock::now();
        render(*e, x, x, l, r);
        std::printf("  cost x%d stereo: %.1f %% of a core\n", dst::osOf(q), 100 * std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() / 2.0);
        delete e;
    }
}

int main()
{
    controls();
    worker();
    bypassMono();
    cost();
    std::printf(fails ? "engine_test: %d FAILED\n" : "engine_test: OK\n", fails);
    return fails ? 1 : 0;
}
