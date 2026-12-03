// VCF-PROFIT's front end (src/VcfProfitPlugin.cpp) with the real filters, driven by a fake VST2 host (common/tests/host_harness.h), under
// ASan/UBSan, and the thread part under TSan (tests/run.sh): identity, the defaults reaching the circuit, the readouts, switch stepping, sound
// through the plugin (CUTOFF, BYPASS, CHANNELS, in-place buffers, block sizes, sample rates), the factory presets, user presets, the state round
// trip, a second thread. Prints OK or the failures.
#include "host_harness.h"

extern "C" float vp_dbg_control(AEffect*, int);

static void basics()
{
    AEffect* e = open();
    char b[64] = {0};
    e->dispatcher(e, effGetEffectName, 0, 0, b, 0);
    CHECK(!std::strcmp(b, "VCF-PROFIT Four Pole Filter"), "name %s", b);
    CHECK(e->numInputs == 2 && e->numOutputs == 2 && e->numParams == NTOTAL, "ins/outs/params %d %d %d", e->numInputs, e->numOutputs, e->numParams);
    for (int i = 0; i < NPARAMS; ++i)
        CHECK(std::fabs(vp_dbg_control(e, i) - (PARAMS[i].nopts ? std::lround(PARAMS[i].def * (PARAMS[i].nopts - 1)) : PARAMS[i].min + PARAMS[i].def * (PARAMS[i].max - PARAMS[i].min))) < 1e-4,
              "default of %s does not reach the circuit (%g)", PARAMS[i].key, vp_dbg_control(e, i));
    CHECK(disp(e, P_CUTOFF) == "1.26 kHz", "CUTOFF readout: %s", disp(e, P_CUTOFF).c_str());
    CHECK(disp(e, P_ENV_AMOUNT) == "+0.0 oct", "ENV readout: %s", disp(e, P_ENV_AMOUNT).c_str());
    CHECK(disp(e, P_MIX) == "100 %", "MIX readout: %s", disp(e, P_MIX).c_str());
    CHECK(disp(e, P_MODE) == "LP 24", "MODE readout: %s", disp(e, P_MODE).c_str());
    e->setParameter(e, P_MODE, 0.25f);   // on the LP 12 position (a button or automation)
    std::vector<float> L, R;
    render(e, std::vector<float>(256, 0), L, R);
    CHECK(vp_dbg_control(e, P_MODE) == 1, "up to LP 12 %g", vp_dbg_control(e, P_MODE));
    close(e);
}

static double through(float cutoff, int effect, double hz, int block = 256, bool inPlace = false, float rate = 48000)
{
    AEffect* e = open(rate, block);
    setp(e, P_CUTOFF, cutoff);
    setp(e, P_EFFECT, (float)effect);
    resume(e);
    std::vector<float> L, R;
    const auto x = sine(hz, 0.6, 0.05f, rate);
    render(e, x, L, R, block, inPlace);
    const double g = rms(L, x.size() / 2, x.size()) / rms(x, x.size() / 2, x.size());
    CHECK(sane(L) && sane(R), "not sane (block %d rate %.0f)", block, rate);
    close(e);
    return 20 * std::log10(g + 1e-12);
}

static void sound()
{
    const double open_ = through(10, 1, 3000), shut = through(2, 1, 3000), byp = through(2, 0, 3000);
    std::printf("  3 kHz: CUTOFF 10 %+.1f dB, CUTOFF 2 %+.1f dB; bypassed %+.1f dB\n", open_, shut, byp);
    CHECK(open_ > shut + 30, "CUTOFF closes the filter (%.1f / %.1f)", open_, shut);
    CHECK(std::fabs(byp) < 0.01, "bypass %.2f", byp);
    const double ref = through(5, 1, 300);
    for (int block : {1, 64, 1024}) CHECK(std::fabs(through(5, 1, 300, block) - ref) < 0.5, "block %d", block);
    CHECK(std::fabs(through(5, 1, 300, 256, true) - ref) < 0.5, "in place");
    for (float rate : {44100.f, 96000.f}) CHECK(std::fabs(through(5, 1, 300, 256, false, rate) - ref) < 1.0, "%.0f Hz", rate);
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
        userPresets(vp_dbg_control, P_CUTOFF, 7.5f, P_INPUT, 6);
        stateRoundTrip(vp_dbg_control, P_RESONANCE, 7.25f, P_CHANNELS, 1);
    }
    return finish();
}
