// MRF-105's front end (src/Mrf105Plugin.cpp) with the real circuit, driven by a fake VST2 host (common/tests/host_harness.h),
// under ASan/UBSan, and the thread part under TSan (tests/run.sh): identity, defaults reaching the circuit, the readouts
// (PATTERN's name by bank, RATE with SYNC and TAP, LFO/SWEEP), TAP TEMPO through the button (and RATE taking it back), the
// clean bypass, STEREO, block sizes and rates, the factory presets, user presets, the state round trip, a second thread.
#include "host_harness.h"

extern "C" float mrf_dbg_control(AEffect*, int);
extern "C" double mrf_dbg_steps(AEffect*);

static void basics()
{
    AEffect* e = open();
    char b[64] = {0};
    e->dispatcher(e, effGetEffectName, 0, 0, b, 0);
    CHECK(!std::strcmp(b, "MRF-105 Filter Array"), "name %s", b);
    CHECK(e->numParams == NTOTAL, "params %d", e->numParams);
    for (int i = 0; i < NPARAMS; ++i)
        CHECK(std::fabs(mrf_dbg_control(e, i) - (PARAMS[i].nopts ? std::lround(PARAMS[i].def * (PARAMS[i].nopts - 1)) : PARAMS[i].min + PARAMS[i].def * (PARAMS[i].max - PARAMS[i].min))) < 1e-4,
              "default of %s does not reach the circuit (%g)", PARAMS[i].key, mrf_dbg_control(e, i));
    CHECK(disp(e, P_PATTERN) == "2 Upward Staircase", "PATTERN A: %s", disp(e, P_PATTERN).c_str());
    setp(e, P_BANK, 1);
    CHECK(disp(e, P_PATTERN) == "2 Downward Staircase", "PATTERN B: %s", disp(e, P_PATTERN).c_str());
    CHECK(disp(e, P_SWEEP) == "LFO x1.00", "LFO/SWEEP in B: %s", disp(e, P_SWEEP).c_str());
    setp(e, P_BANK, 0);
    setp(e, P_SWEEP, 0);
    CHECK(disp(e, P_SWEEP) == "SHIFT +0%", "LFO/SWEEP in A: %s", disp(e, P_SWEEP).c_str());
    CHECK(disp(e, P_RATE) == "2.5 steps/s", "RATE: %s", disp(e, P_RATE).c_str());
    setp(e, P_SYNC, 1);
    CHECK(disp(e, P_RATE) == "SYNC 1/16", "RATE SYNC: %s", disp(e, P_RATE).c_str());
    close(e);
}

static void tapTempo()
{
    AEffect* e = open();
    std::vector<float> L, R, gap(24000 - 256, 0.0f);
    for (int i = 0; i < 3; ++i)
    {
        pd_dbg_no_guards(e);
        setp(e, kTap, 1);
        render(e, std::vector<float>(256, 0.0f), L, R);
        pd_dbg_tick(e);
        setp(e, kTap, 0);
        render(e, gap, L, R);
    }
    CHECK(std::fabs(mrf_dbg_steps(e) - 4) < 0.1, "three taps 0.5 s apart: 4 steps/s (%g)", mrf_dbg_steps(e));
    pd_dbg_tick(e);
    CHECK(disp(e, P_RATE).rfind("TAP", 0) == 0, "RATE reads TAP: %s", disp(e, P_RATE).c_str());
    setp(e, P_RATE, 5);
    render(e, std::vector<float>(256, 0.0f), L, R);
    CHECK(std::fabs(mrf_dbg_steps(e) - 2.5) < 1e-6, "turning RATE takes it back (%g)", mrf_dbg_steps(e));
    close(e);
}

static void sound()
{
    for (int effect : {1, 0})
        for (int block : {1, 256, 1024})
        {
            AEffect* e = open(48000, block);
            setp(e, P_EFFECT, (float)effect);
            std::vector<float> L, R;
            const auto x = sine(440, 1.0, 0.2f);
            render(e, x, L, R, block);
            CHECK(sane(L) && sane(R), "sane");
            if (!effect) CHECK(std::fabs(rms(L, 24000, 48000) - rms(x, 24000, 48000)) < 1e-6, "bypass clean");
            else CHECK(rms(L, 24000, 48000) > 1e-3, "sound (block %d)", block);
            close(e);
        }
    for (float rate : {44100.f, 96000.f})
    {
        AEffect* e = open(rate);
        std::vector<float> L, R;
        render(e, sine(440, 1.0, 0.2f, rate), L, R);
        CHECK(sane(L) && rms(L, (size_t)rate / 2, (size_t)rate) > 1e-3, "%.0f Hz", rate);
        close(e);
    }
}

int main(int argc, char** argv)
{
    const std::string what = argc > 1 ? argv[1] : "all";
    if (what == "threads")
        threads();
    else
    {
        basics();
        tapTempo();
        sound();
        // a tone in every band (a pattern may leave one filter shut for seconds)
        std::vector<float> chord((size_t)(3 * 48000), 0.0f);
        for (double f : {200.0, 300.0, 450.0, 675.0, 1000.0, 1500.0, 2200.0, 3400.0})
            for (size_t i = 0; i < chord.size(); ++i) chord[i] += 0.05f * (float)std::sin(2 * M_PI * f * (double)i / 48000);
        factoryPresets(chord, 24000, chord.size(), 1e-3);
        userPresets(mrf_dbg_control, P_ENVELOPE, 7.5f, P_BANK, 1);
        stateRoundTrip(mrf_dbg_control, P_SLIDER_3, 3.25f, P_PATTERN, 6);
    }
    return finish();
}
