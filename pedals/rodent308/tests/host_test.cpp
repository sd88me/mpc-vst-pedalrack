// RODENT-308's front end (src/Rodent308Plugin.cpp) with the real circuit, driven by a fake VST2 host (common/tests/host_harness.h),
// under ASan/UBSan, and the thread part under TSan (tests/run.sh): identity, the defaults reaching the circuit, the readouts,
// switch stepping, sound through the plugin (DISTORTION, BYPASS, CHANNELS, in-place buffers, block sizes, sample rates), the
// factory presets, user presets, the state round trip, a second thread. Prints OK or the failures.
#include "host_harness.h"

extern "C" float rodent_dbg_control(AEffect*, int);

static void basics()
{
    AEffect* e = open();
    char b[64] = {0};
    e->dispatcher(e, effGetEffectName, 0, 0, b, 0);
    CHECK(!std::strcmp(b, "RODENT-308 Distortion"), "name %s", b);
    CHECK(e->numInputs == 2 && e->numOutputs == 2 && e->numParams == NTOTAL, "ins/outs/params %d %d %d", e->numInputs, e->numOutputs, e->numParams);
    for (int i = 0; i < NPARAMS; ++i)
        CHECK(std::fabs(rodent_dbg_control(e, i) - (PARAMS[i].nopts ? std::lround(PARAMS[i].def * (PARAMS[i].nopts - 1)) : PARAMS[i].min + PARAMS[i].def * (PARAMS[i].max - PARAMS[i].min))) < 1e-4,
              "default of %s does not reach the circuit (%g)", PARAMS[i].key, rodent_dbg_control(e, i));
    CHECK(disp(e, P_DISTORTION) == "5.0", "DISTORTION readout: %s", disp(e, P_DISTORTION).c_str());
    CHECK(disp(e, P_INPUT) == "+0.0 dB", "INPUT readout: %s", disp(e, P_INPUT).c_str());
    CHECK(disp(e, P_QUALITY) == "x4", "QUALITY readout: %s", disp(e, P_QUALITY).c_str());
    // a switch steps one position per Q-Link tick: from x4 a move down is x8 BEST, then back
    e->setParameter(e, P_QUALITY, 0.4f);
    std::vector<float> L, R;
    render(e, std::vector<float>(256, 0), L, R);
    CHECK(rodent_dbg_control(e, P_QUALITY) == 0, "down to x8 %g", rodent_dbg_control(e, P_QUALITY));
    e->setParameter(e, P_QUALITY, 0.5f); // on the x4 position (a button or automation)
    render(e, std::vector<float>(256, 0), L, R);
    CHECK(rodent_dbg_control(e, P_QUALITY) == 1, "up to x4 %g", rodent_dbg_control(e, P_QUALITY));
    close(e);
}

static double through(float dist, int effect, int block = 256, bool inPlace = false, float rate = 48000, int quality = 1)
{
    AEffect* e = open(rate, block);
    setp(e, P_DISTORTION, dist);
    setp(e, P_EFFECT, (float)effect);
    setp(e, P_QUALITY, (float)quality);
    std::vector<float> L, R;
    const auto x = sine(220, 0.6, 0.1f, rate);
    render(e, x, L, R, block, inPlace);
    const double g = rms(L, x.size() / 2, x.size()) / rms(x, x.size() / 2, x.size());
    CHECK(sane(L) && sane(R), "not sane (block %d rate %.0f)", block, rate);
    close(e);
    return 20 * std::log10(g + 1e-12);
}

static void sound()
{
    const double lo = through(0, 1), hi = through(10, 1), byp = through(10, 0);
    std::printf("  220 Hz at -20 dBFS: DISTORTION 0 %+.1f dB, 10 %+.1f dB; bypassed %+.1f dB\n", lo, hi, byp);
    CHECK(hi > lo + 10, "DISTORTION adds gain (%.1f / %.1f)", lo, hi);
    CHECK(std::fabs(byp) < 0.01, "bypass %.2f", byp);
    const double ref = through(5, 1);
    for (int block : {1, 64, 1024})
        CHECK(std::fabs(through(5, 1, block) - ref) < 0.5, "block %d", block);
    CHECK(std::fabs(through(5, 1, 256, true) - ref) < 0.5, "in place");
    for (float rate : {44100.f, 96000.f})
        CHECK(std::fabs(through(5, 1, 256, false, rate) - ref) < 1.0, "%.0f Hz", rate);
    CHECK(std::fabs(through(5, 1, 256, false, 48000, 2) - ref) < 1.0, "x2");
    // CHANNELS: STEREO keeps the sides apart, MONO puts the circuit on both
    AEffect* e = open();
    std::vector<float> a = sine(300, 0.5, 0.2f), z(a.size(), 0.0f), oa(256), ob(256);
    for (int pass = 0; pass < 2; ++pass)
    {
        if (pass) setp(e, P_CHANNELS, 1);
        double l = 0, r = 0;
        for (size_t p = 0; p + 256 <= a.size(); p += 256)
        {
            float* in[2] = {a.data() + p, z.data() + p};
            float* out[2] = {oa.data(), ob.data()};
            e->processReplacing(e, in, out, 256);
            if (p > a.size() / 2) for (int i = 0; i < 256; ++i) { l += oa[i] * oa[i]; r += ob[i] * ob[i]; }
        }
        if (!pass) CHECK(l > 1e-2 && r < 1e-6, "STEREO keeps the sides apart (%g / %g)", l, r);
        else CHECK(r > 1e-3 && std::fabs(l - r) < 1e-6 * l, "MONO: one circuit on both (%g / %g)", l, r);
    }
    close(e);
}

int main(int argc, char** argv)
{
    const std::string what = argc > 1 ? argv[1] : "all";
    if (what == "threads")
        threads();
    else
    {
        basics();
        sound();
        factoryPresets(sine(110, 1.0, 0.3f), 24000, 48000, 1e-3);
        userPresets(rodent_dbg_control, P_DISTORTION, 7.5f, P_INPUT, 6);
        stateRoundTrip(rodent_dbg_control, P_FILTER, 7.25f, P_CHANNELS, 1);
    }
    return finish();
}
