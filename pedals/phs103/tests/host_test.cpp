// PHS-103's front end (src/Phs103Plugin.cpp) with the real circuit, driven by a fake VST2 host (common/tests/host_harness.h),
// under ASan/UBSan, and the thread part under TSan (tests/run.sh): identity, defaults reaching the circuit, the readouts
// (RATE with LO / HI / SYNC, SWEEP in Hz), the notch where SWEEP says, AUDIO | AUX, the clean bypass, block sizes and rates,
// the factory presets, user presets, the state round trip, a second thread. Prints OK or the failures.
#include "host_harness.h"
#include "engine.h" // (the Outputs names)

extern "C" float phs_dbg_control(AEffect*, int);

static void basics()
{
    AEffect* e = open();
    char b[64] = {0};
    e->dispatcher(e, effGetEffectName, 0, 0, b, 0);
    CHECK(!std::strcmp(b, "PHS-103 Phaser"), "name %s", b);
    CHECK(e->numInputs == 2 && e->numOutputs == 2 && e->numParams == NTOTAL, "ins/outs/params");
    for (int i = 0; i < NPARAMS; ++i)
        CHECK(std::fabs(phs_dbg_control(e, i) - (PARAMS[i].nopts ? std::lround(PARAMS[i].def * (PARAMS[i].nopts - 1)) : PARAMS[i].min + PARAMS[i].def * (PARAMS[i].max - PARAMS[i].min))) < 1e-4,
              "default of %s does not reach the circuit (%g)", PARAMS[i].key, phs_dbg_control(e, i));
    CHECK(disp(e, P_RATE) == "0.32 Hz", "RATE LO: %s", disp(e, P_RATE).c_str());
    setp(e, P_LFO_RANGE, 1);
    CHECK(disp(e, P_RATE) == "32 Hz", "RATE HI: %s", disp(e, P_RATE).c_str());
    setp(e, P_LFO_SYNC, 1);
    CHECK(disp(e, P_RATE) == "SYNC 1/1", "RATE SYNC: %s", disp(e, P_RATE).c_str());
    CHECK(disp(e, P_SWEEP) == "1.10 kHz", "SWEEP: %s", disp(e, P_SWEEP).c_str());
    CHECK(disp(e, P_OUTPUTS) == "AUDIO", "OUTPUTS: %s", disp(e, P_OUTPUTS).c_str());
    close(e);
}

// L and R gain (dB) of a tone through the plugin, LFO off.
static void tone(double hz, int outputs, int effect, double& gl, double& gr, int block = 256, float rate = 48000)
{
    AEffect* e = open(rate, block);
    setp(e, P_AMOUNT, 0);
    setp(e, P_OUTPUTS, (float)outputs);
    setp(e, P_EFFECT, (float)effect);
    std::vector<float> L, R;
    const auto x = sine(hz, 0.8, 0.05f, rate);
    render(e, x, L, R, block);
    CHECK(sane(L) && sane(R), "tone not sane");
    const double in = rms(x, x.size() / 2, x.size());
    gl = 20 * std::log10(rms(L, x.size() / 2, x.size()) / in + 1e-12);
    gr = 20 * std::log10(rms(R, x.size() / 2, x.size()) / in + 1e-12);
    close(e);
}

static void sound()
{
    double l, r;
    tone(1100, phs::kAudio, 1, l, r);
    std::printf("  AUDIO at the middle notch (1.1 kHz): %.1f dB\n", l);
    CHECK(l < -25 && std::fabs(l - r) < 0.1, "AUDIO notch on both sides %.1f / %.1f", l, r);
    tone(1100, phs::kAudioAux, 1, l, r);
    CHECK(l < -25 && r > -2, "AUDIO | AUX: notch left, peak right (%.1f / %.1f)", l, r);
    tone(1100, phs::kAudio, 0, l, r);
    CHECK(std::fabs(l) < 0.05 && std::fabs(r) < 0.05, "bypass clean (%.2f / %.2f)", l, r);
    for (int block : {1, 64, 1024}) { tone(1100, phs::kAudio, 1, l, r, block); CHECK(l < -25, "block %d notch %.1f", block, l); }
    for (float rate : {44100.f, 96000.f}) { tone(1100, phs::kAudio, 1, l, r, 256, rate); CHECK(l < -25, "%.0f Hz notch %.1f", rate, l); }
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
        factoryPresets(sine(220, 1.0, 0.3f), 24000, 48000, 1e-3);
        userPresets(phs_dbg_control, P_RESONANCE, 7.5f, P_STAGES, 1);
        stateRoundTrip(phs_dbg_control, P_SWEEP, 7.25f, P_LFO_RANGE, 1);
    }
    return finish();
}
