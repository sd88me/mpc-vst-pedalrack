// LPF-101's front end (src/Lpf101Plugin.cpp) with the real circuit, driven by a fake VST2 host (common/tests/host_harness.h),
// under ASan/UBSan, and the thread part under TSan (tests/run.sh): identity, the defaults reaching the circuit, the readouts,
// switch stepping, sound through the plugin (the cutoff where CUTOFF says, BYPASS, CHANNELS, in-place buffers, block sizes,
// sample rates), the factory presets, user presets, the state round trip, a second thread. Prints OK or the failures.
#include "host_harness.h"

extern "C" float lpf_dbg_control(AEffect*, int);

static void basics()
{
    AEffect* e = open();
    char b[64] = {0};
    e->dispatcher(e, effGetEffectName, 0, 0, b, 0);
    CHECK(!std::strcmp(b, "LPF-101 Lowpass Filter"), "name %s", b);
    CHECK(e->numInputs == 2 && e->numOutputs == 2 && e->numParams == NTOTAL, "ins/outs/params %d %d %d", e->numInputs, e->numOutputs, e->numParams);
    for (int i = 0; i < NPARAMS; ++i)
        CHECK(std::fabs(lpf_dbg_control(e, i) - (PARAMS[i].nopts ? std::lround(PARAMS[i].def * (PARAMS[i].nopts - 1)) : PARAMS[i].min + PARAMS[i].def * (PARAMS[i].max - PARAMS[i].min))) < 1e-4,
              "default of %s does not reach the circuit (%g)", PARAMS[i].key, lpf_dbg_control(e, i));
    CHECK(disp(e, P_CUTOFF) == "250 Hz", "CUTOFF readout at 4: %s", disp(e, P_CUTOFF).c_str());
    setp(e, P_CUTOFF, 7.5f);
    CHECK(disp(e, P_CUTOFF) == "2.83 kHz", "CUTOFF readout at 7.5: %s", disp(e, P_CUTOFF).c_str());
    setp(e, P_CUTOFF, 10);
    CHECK(disp(e, P_CUTOFF) == "12.0 kHz", "CUTOFF readout at 10: %s", disp(e, P_CUTOFF).c_str());
    CHECK(disp(e, P_OUTPUT) == "+0.0 dB", "OUTPUT readout: %s", disp(e, P_OUTPUT).c_str());
    CHECK(disp(e, P_RESONANCE) == "6.0", "RESONANCE readout: %s", disp(e, P_RESONANCE).c_str());
    CHECK(disp(e, P_POLES) == "4-POLE", "MODE readout: %s", disp(e, P_POLES).c_str());
    // a switch steps one position per Q-Link tick, the way it turns: from 4-POLE any move down is 2-POLE, and back
    e->setParameter(e, P_POLES, 0.6f);
    std::vector<float> L, R;
    render(e, std::vector<float>(256, 0), L, R);
    CHECK(lpf_dbg_control(e, P_POLES) == 0, "down to 2-POLE %g", lpf_dbg_control(e, P_POLES));
    e->setParameter(e, P_POLES, 0.8f);
    render(e, std::vector<float>(256, 0), L, R);
    CHECK(lpf_dbg_control(e, P_POLES) == 1, "up to 4-POLE %g", lpf_dbg_control(e, P_POLES));
    close(e);
}

static double toneThrough(float cutoff, double hz, int effect, int channels = 0, int block = 256, bool inPlace = false, float rate = 48000)
{
    AEffect* e = open(rate, block);
    setp(e, P_AMOUNT, 0);
    setp(e, P_RESONANCE, 0);
    setp(e, P_CUTOFF, cutoff);
    setp(e, P_EFFECT, (float)effect);
    setp(e, P_CHANNELS, (float)channels);
    std::vector<float> L, R;
    const auto x = sine(hz, 1.0, 0.1f, rate);
    render(e, x, L, R, block, inPlace);
    const double g = rms(L, x.size() / 2, x.size()) / rms(x, x.size() / 2, x.size());
    CHECK(sane(L) && sane(R), "tone %.0f Hz not sane", hz);
    close(e);
    return 20 * std::log10(g + 1e-12);
}

static void sound()
{
    const double pass = toneThrough(4, 60, 1), stop = toneThrough(4, 4000, 1), byp = toneThrough(4, 4000, 0);
    std::printf("  CUTOFF 250 Hz: 60 Hz %+.1f dB, 4 kHz %+.1f dB; bypassed 4 kHz %+.1f dB\n", pass, stop, byp);
    CHECK(std::fabs(pass) < 2.5, "passband %.1f", pass);
    CHECK(stop < -55, "stopband %.1f", stop);
    CHECK(std::fabs(byp) < 2, "bypass %.1f", byp);
    // block sizes, in-place buffers and sample rates give the same filter
    for (int block : {1, 64, 1024})
        CHECK(std::fabs(toneThrough(5, 500, 1, 0, block) + 11) < 2.5, "block %d at the cutoff", block);
    CHECK(std::fabs(toneThrough(5, 500, 1, 0, 256, true) + 11) < 2.5, "in place");
    for (float rate : {44100.f, 96000.f})
        CHECK(std::fabs(toneThrough(5, 500, 1, 0, 256, false, rate) + 11) < 2.5, "%.0f Hz at the cutoff", rate);
    // CHANNELS: STEREO keeps the sides apart, MONO puts L+R on both
    AEffect* e = open();
    setp(e, P_CUTOFF, 9);
    std::vector<float> a = sine(300, 0.5, 0.2f), z(a.size(), 0.0f), oa(256), ob(256);
    double l = 0, r = 0;
    for (int pass2 = 0; pass2 < 2; ++pass2)
    {
        if (pass2) { setp(e, P_CHANNELS, 1); }
        l = r = 0;
        for (size_t p = 0; p + 256 <= a.size(); p += 256)
        {
            float* in[2] = {a.data() + p, z.data() + p};
            float* out[2] = {oa.data(), ob.data()};
            e->processReplacing(e, in, out, 256);
            if (p > a.size() / 2) for (int i = 0; i < 256; ++i) { l += oa[i] * oa[i]; r += ob[i] * ob[i]; }
        }
        if (!pass2) CHECK(l > 1 && r < 1e-4, "STEREO keeps the sides apart (%g / %g)", l, r);
        else CHECK(r > 0.1 && std::fabs(l - r) < 1e-3 * l, "MONO: L+R on both (%g / %g)", l, r);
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
        userPresets(lpf_dbg_control, P_RESONANCE, 7.5f, P_SMOOTH, 0);
        stateRoundTrip(lpf_dbg_control, P_CUTOFF, 7.25f, P_POLES, 0);
    }
    return finish();
}
