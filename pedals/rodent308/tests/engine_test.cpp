// RODENT-308's circuit side alone (src/engine.h around Lemus's RAT, src/rat/): the plugin's engine is Lemus's channel sample
// for sample, DISTORTION adds harmonics, FILTER darkens, VOLUME is monotonic, the solver converges at every corner, every
// QUALITY and a hot input, BYPASS is bit-exact, the lockstep and MONO paths, sleep and wake. Prints OK or the failures.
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

static void render(rodent::Engine& e, const std::vector<float>& l, const std::vector<float>& r, std::vector<float>& ol, std::vector<float>& orr, int block = 256)
{
    ol.assign(l.size(), 0); orr.assign(l.size(), 0);
    for (size_t p = 0; p < l.size(); p += block)
    {
        const int n = (int)std::min<size_t>(block, l.size() - p);
        e.process(l.data() + p, r.data() + p, ol.data() + p, orr.data() + p, n);
    }
}

// amplitude of the k-th harmonic of f over the second half
static double harmonic(const std::vector<float>& y, double f, int k)
{
    double re = 0, im = 0;
    const size_t a = y.size() / 2;
    const size_t n = (size_t)(std::floor((y.size() - a) * f / kRate) * kRate / f); // whole cycles
    for (size_t i = 0; i < n; ++i)
    {
        const double ph = 2 * M_PI * f * k * (double)i / kRate;
        re += y[a + i] * std::cos(ph);
        im += y[a + i] * std::sin(ph);
    }
    return 2 * std::hypot(re, im) / n;
}

static double rms(const std::vector<float>& y)
{
    double s = 0;
    for (size_t i = y.size() / 2; i < y.size(); ++i) s += (double)y[i] * y[i];
    return std::sqrt(s / (y.size() - y.size() / 2));
}

static bool sane(const std::vector<float>& y)
{
    for (float v : y) if (!std::isfinite(v) || std::fabs(v) > 8) return false;
    return true;
}

struct Run
{
    std::vector<float> l, r;
};

static Run play(rodent::Controls c, const std::vector<float>& x, const std::vector<float>* xr = nullptr)
{
    rodent::Engine e;
    e.c = c;
    e.prepare(kRate);
    Run o;
    render(e, x, xr ? *xr : x, o.l, o.r);
    return o;
}

static void sameAsLemus()
{
    // x8 at 48 kHz is Lemus's own choice: the engine (lockstep, one side) must be its channel sample for sample
    rodent::Controls c;
    c.quality = 0;
    c.distortion = 7;
    c.filter = 3;
    c.volume = 6;
    const auto x = sine(220, 0.5, 0.4f);
    const Run o = play(c, x);
    rat::Channel ch;
    ch.pedal().setCalibration(rat::capturedCalibration());
    rat::Controls k{0.7, 0.3, 0.6};
    ch.pedal().setControls(k, true);
    ch.prepare(kRate);
    double worst = 0;
    for (size_t i = 0; i < x.size(); ++i) worst = std::max(worst, std::fabs((double)(float)ch.process(x[i]) - o.l[i]));
    std::printf("  against Lemus's channel at x8: worst difference %.3g\n", worst);
    CHECK(worst < 1e-6, "the engine is not Lemus's channel (%g)", worst);
    CHECK(o.l == o.r, "identical sides give identical outputs");
}

static void knobs()
{
    const auto x = sine(110, 1.0, 0.2f);
    double h3[3], tilt[3], vol[3];
    const float set[3] = {1, 5, 10};
    for (int i = 0; i < 3; ++i)
    {
        rodent::Controls c;
        c.distortion = set[i];
        c.filter = 0;
        Run o = play(c, x);
        h3[i] = harmonic(o.l, 110, 3) / harmonic(o.l, 110, 1);
        CHECK(sane(o.l), "DISTORTION %g not sane", set[i]);
        c.distortion = 7;
        c.filter = set[i] - 1;
        o = play(c, x);
        tilt[i] = harmonic(o.l, 110, 40) / harmonic(o.l, 110, 1);
        c.filter = 4;
        c.volume = set[i] - 1;
        o = play(c, x);
        vol[i] = rms(o.l);
    }
    std::printf("  3rd harmonic / fundamental at DISTORTION 1/5/10: %.3f %.3f %.3f\n", h3[0], h3[1], h3[2]);
    std::printf("  40th (4.4 kHz) / fundamental at FILTER 0/4/9: %.4f %.4f %.4f\n", tilt[0], tilt[1], tilt[2]);
    std::printf("  output rms at VOLUME 0/4/9: %.4f %.4f %.4f\n", vol[0], vol[1], vol[2]);
    CHECK(h3[0] < h3[1] && h3[1] < h3[2] * 1.05, "DISTORTION adds harmonics");
    CHECK(tilt[0] > tilt[1] && tilt[1] > 3 * tilt[2], "FILTER darkens (clockwise is darker)");
    CHECK(vol[0] < 0.01 && vol[0] < vol[1] && vol[1] < vol[2], "VOLUME rises");
}

static void corners()
{
    // the solver converges at every knob corner, every QUALITY, a hot input (+24 dB, 0 dBFS square-ish) and a quiet one
    const auto x = sine(82.4, 0.3, 0.9f);
    long worst = 0;
    bool ok = true;
    for (int q = 0; q < 3; ++q)
        for (float d : {0.f, 10.f})
            for (float f : {0.f, 10.f})
                for (float in : {-12.f, 24.f})
                {
                    rodent::Controls c;
                    c.quality = q;
                    c.distortion = d;
                    c.filter = f;
                    c.volume = 10;
                    c.input = in;
                    rodent::Engine e;
                    e.c = c;
                    e.prepare(kRate);
                    Run o;
                    render(e, x, x, o.l, o.r);
                    ok = ok && sane(o.l);
                    worst = std::max(worst, e.channel(0).pedal().failures());
                }
    std::printf("  corners x 3 QUALITY x 2 levels: unconverged solves %ld\n", worst);
    CHECK(ok, "a corner is not sane");
    CHECK(worst == 0, "Newton hit its limit (%ld)", worst);
}

static void quality()
{
    const auto x = sine(220, 0.5, 0.2f);
    double lv[3];
    for (int q = 0; q < 3; ++q)
    {
        rodent::Controls c;
        c.quality = q;
        lv[q] = rms(play(c, x).l);
    }
    std::printf("  rms at x8 / x4 / x2: %.4f %.4f %.4f\n", lv[0], lv[1], lv[2]);
    CHECK(std::fabs(20 * std::log10(lv[1] / lv[0])) < 0.5 && std::fabs(20 * std::log10(lv[2] / lv[0])) < 1.0, "QUALITY changes the level");
    // switching QUALITY while running rebuilds at the new factor
    rodent::Engine e;
    e.prepare(kRate);
    CHECK(e.factor() == 4, "default x4 (%d)", e.factor());
    std::vector<float> ol, orr;
    e.c.quality = 0;
    render(e, x, x, ol, orr);
    CHECK(e.factor() == 8 && sane(ol), "QUALITY to x8 (%d)", e.factor());
}

static void bypass()
{
    rodent::Engine e;
    e.prepare(kRate);
    const auto x = sine(330, 0.3, 0.5f);
    std::vector<float> ol, orr;
    e.c.effect = 0;
    e.c.output = 6;
    render(e, x, x, ol, orr);
    bool exact = true;
    for (size_t i = (size_t)(0.01 * kRate); i < x.size(); ++i) exact = exact && ol[i] == x[i] && orr[i] == x[i];
    CHECK(exact, "bypass is the input, bit for bit (OUTPUT does not touch it)");
    e.c.effect = 1;
    render(e, x, x, ol, orr);
    CHECK(rms(ol) > 0.01 && sane(ol), "back on after bypass (%g)", rms(ol));
}

static void sides()
{
    // different sides: two circuits; MONO: L+R through one, on both
    const auto a = sine(200, 0.4, 0.3f), z = std::vector<float>(a.size(), 0.0f);
    rodent::Controls c;
    Run o = play(c, a, &z);
    CHECK(rms(o.l) > 0.01 && rms(o.r) < 1e-4, "STEREO keeps the sides apart (%g / %g)", rms(o.l), rms(o.r));
    c.mono = 1;
    o = play(c, a, &z);
    CHECK(o.l == o.r && rms(o.l) > 0.01, "MONO: one circuit on both (%g)", rms(o.l));
}

static void sleepWake()
{
    rodent::Engine e;
    e.prepare(kRate);
    std::vector<float> s((size_t)(0.5 * kRate), 0.0f), ol, orr;
    render(e, s, s, ol, orr);
    CHECK(e.asleep(0), "asleep after silence");
    auto x = sine(150, 0.1, 0.3f);
    render(e, x, x, ol, orr);
    CHECK(!e.asleep(0) && rms(ol) > 0.01, "wakes on input (%g)", rms(ol));
}

static void cost()
{
    const auto x = sine(110, 2.0, 0.3f);
    const auto y = sine(165, 2.0, 0.3f);
    for (int q = 0; q < 3; ++q)
        for (int stereo = 0; stereo < 2; ++stereo)
        {
            rodent::Engine e;
            e.c.quality = q;
            e.c.distortion = 8;
            e.prepare(kRate);
            std::vector<float> ol, orr;
            const auto t0 = std::chrono::steady_clock::now();
            render(e, x, stereo ? y : x, ol, orr);
            const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
            std::printf("  cost x%d %s: %.1f %% of a core\n", rodent::qualityFactor(q), stereo ? "stereo" : "mono", 100 * s / 2.0);
        }
}

int main()
{
    sameAsLemus();
    knobs();
    corners();
    quality();
    bypass();
    sides();
    sleepWake();
    cost();
    std::printf(fails ? "engine_test: %d FAILED\n" : "engine_test: OK\n", fails);
    return fails ? 1 : 0;
}
