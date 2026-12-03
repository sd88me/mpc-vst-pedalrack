// CFX-108's front end (src/Cfx108Plugin.cpp) with the real circuit, driven by a fake VST2 host (common/tests/host_harness.h),
// under ASan/UBSan, and the thread part under TSan (tests/run.sh): identity, the defaults reaching the circuit, the readouts,
// TAP TEMPO, a MIDI note setting the delay time (and TIME taking it back), sound through the plugin (BYPASS, R OUT, block
// sizes, in-place buffers, sample rates), the factory presets, user presets, the state round trip, a second thread.
#include "host_harness.h"

extern "C" float cfx_dbg_control(AEffect*, int);
extern "C" double cfx_dbg_delay(AEffect*);

static void basics()
{
    AEffect* e = open();
    char b[64] = {0};
    e->dispatcher(e, effGetEffectName, 0, 0, b, 0);
    CHECK(!std::strcmp(b, "CFX-108 Chorus Flanger"), "name %s", b);
    CHECK(e->numInputs == 2 && e->numOutputs == 2 && e->numParams == NTOTAL, "ins/outs/params %d %d %d", e->numInputs, e->numOutputs, e->numParams);
    for (int i = 0; i < NPARAMS; ++i)
        CHECK(std::fabs(cfx_dbg_control(e, i) - (PARAMS[i].nopts ? std::lround(PARAMS[i].def * (PARAMS[i].nopts - 1)) : PARAMS[i].min + PARAMS[i].def * (PARAMS[i].max - PARAMS[i].min))) < 1e-4,
              "default of %s does not reach the circuit (%g)", PARAMS[i].key, cfx_dbg_control(e, i));
    std::vector<float> L, R;
    render(e, std::vector<float>(4800, 0.0f), L, R);
    pd_dbg_tick(e);
    CHECK(disp(e, P_FEEDBACK) == "0", "FEEDBACK at mid: %s", disp(e, P_FEEDBACK).c_str());
    CHECK(disp(e, P_OUTPUT) == "+0.0 dB", "OUTPUT at mid: %s", disp(e, P_OUTPUT).c_str());
    CHECK(disp(e, P_RATE).find(" Hz") != std::string::npos, "RATE in Hz: %s", disp(e, P_RATE).c_str());
    CHECK(disp(e, P_TIME).find(" ms") != std::string::npos, "TIME in ms: %s", disp(e, P_TIME).c_str());
    CHECK(disp(e, P_WAVE) == "SINE" && disp(e, P_RANGE) == "CHORUS", "switches %s %s", disp(e, P_WAVE).c_str(), disp(e, P_RANGE).c_str());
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
    pd_dbg_tick(e);
    CHECK(disp(e, P_RATE) == "TAP 2.00 Hz", "three taps 0.5 s apart: %s", disp(e, P_RATE).c_str());
    setp(e, P_RATE, 5);
    render(e, std::vector<float>(256, 0.0f), L, R);
    pd_dbg_tick(e);
    CHECK(disp(e, P_RATE).rfind("TAP", 0) != 0, "RATE takes it back: %s", disp(e, P_RATE).c_str());
    close(e);
}

static void note(AEffect* e, int n)
{
    VstMidiEvent m;
    std::memset(&m, 0, sizeof m);
    m.type = kVstMidiType;
    m.byteSize = sizeof m;
    m.midiData[0] = (char)0x90;
    m.midiData[1] = (char)n;
    m.midiData[2] = 100;
    std::vector<char> raw(sizeof(VstEvents) + 2 * sizeof(VstEvent*));
    VstEvents* evs = reinterpret_cast<VstEvents*>(raw.data());
    evs->numEvents = 1;
    evs->events[0] = reinterpret_cast<VstEvent*>(&m);
    e->dispatcher(e, effProcessEvents, 0, 0, evs, 0);
}

static void midiNotes()
{
    AEffect* e = open();
    setp(e, P_RANGE, 0);
    setp(e, P_AMOUNT, 0);
    std::vector<float> L, R;
    note(e, 69);
    render(e, std::vector<float>(9600, 0.0f), L, R);
    CHECK(std::fabs(cfx_dbg_delay(e) - 1 / 440.0) < 3e-5, "A4 sets 2.27 ms (%g)", cfx_dbg_delay(e));
    setp(e, P_TIME, 0);
    render(e, std::vector<float>(9600, 0.0f), L, R);
    CHECK(cfx_dbg_delay(e) < 0.8e-3, "TIME takes it back (%g)", cfx_dbg_delay(e));
    close(e);
}

static double through(int effect, int block = 256, bool inPlace = false, float rate = 48000, double* rr = nullptr)
{
    AEffect* e = open(rate, block);
    setp(e, P_EFFECT, (float)effect);
    std::vector<float> L, R;
    const auto x = sine(220, 0.6, 0.2f, rate);
    render(e, x, L, R, block, inPlace);
    CHECK(sane(L) && sane(R), "not sane (block %d rate %.0f)", block, rate);
    const double g = rms(L, x.size() / 2, x.size()) / rms(x, x.size() / 2, x.size());
    if (rr) *rr = rms(R, x.size() / 2, x.size()) / rms(x, x.size() / 2, x.size());
    close(e);
    return 20 * std::log10(g + 1e-12);
}

static void sound()
{
    double r = 0;
    const double on = through(1, 256, false, 48000, &r), byp = through(0);
    std::printf("  220 Hz: on L %+.1f dB R %+.1f dB; bypassed %+.2f dB\n", on, 20 * std::log10(r), byp);
    CHECK(std::fabs(byp) < 0.01, "bypass %.2f", byp);
    CHECK(on > -12 && on < 6, "level on %.1f", on);
    for (int block : {1, 64, 1024})
        CHECK(std::fabs(through(1, block) - on) < 1.5, "block %d", block);
    CHECK(std::fabs(through(1, 256, true) - on) < 1.5, "in place");
    for (float rate : {44100.f, 96000.f})
        CHECK(std::fabs(through(1, 256, false, rate) - on) < 3.0, "%.0f Hz", rate);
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
        midiNotes();
        sound();
        factoryPresets(sine(220, 1.0, 0.3f), 24000, 48000, 1e-3);
        userPresets(cfx_dbg_control, P_FEEDBACK, 7.5f, P_RANGE, 0);
        stateRoundTrip(cfx_dbg_control, P_TIME, 7.25f, P_WAVE, 3);
    }
    return finish();
}
