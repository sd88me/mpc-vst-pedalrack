// FRQ-107's front end (src/Frq107Plugin.cpp) with the real circuit, driven by a fake VST2 host (common/tests/host_harness.h),
// under ASan/UBSan, and the thread part under TSan (tests/run.sh): identity, the defaults reaching the circuit, the readouts,
// a MIDI note setting the VCO (and FREQ taking it back), sound through the plugin (BYPASS, block sizes, in-place buffers,
// sample rates), the factory presets, user presets, the state round trip, a second thread.
#include "host_harness.h"

extern "C" float frq_dbg_control(AEffect*, int);
extern "C" double frq_dbg_hz(AEffect*);

static void basics()
{
    AEffect* e = open();
    char b[64] = {0};
    e->dispatcher(e, effGetEffectName, 0, 0, b, 0);
    CHECK(!std::strcmp(b, "FRQ-107 Sync Oscillator"), "name %s", b);
    CHECK(e->numInputs == 2 && e->numOutputs == 2 && e->numParams == NTOTAL, "ins/outs/params %d %d %d", e->numInputs, e->numOutputs, e->numParams);
    for (int i = 0; i < NPARAMS; ++i)
        CHECK(std::fabs(frq_dbg_control(e, i) - (PARAMS[i].nopts ? std::lround(PARAMS[i].def * (PARAMS[i].nopts - 1)) : PARAMS[i].min + PARAMS[i].def * (PARAMS[i].max - PARAMS[i].min))) < 1e-4,
              "default of %s does not reach the circuit (%g)", PARAMS[i].key, frq_dbg_control(e, i));
    CHECK(disp(e, P_FREQ) == "132 Hz", "FREQ at 4: %s", disp(e, P_FREQ).c_str());
    setp(e, P_FREQ, 10);
    CHECK(disp(e, P_FREQ) == "1.60 kHz", "FREQ at 10: %s", disp(e, P_FREQ).c_str());
    CHECK(disp(e, P_WAVE) == "SAW/SQR", "WAVE at 5: %s", disp(e, P_WAVE).c_str());
    setp(e, P_WAVE, 0);
    CHECK(disp(e, P_WAVE) == "TRI", "WAVE at 0: %s", disp(e, P_WAVE).c_str());
    CHECK(disp(e, P_OUTPUT) == "+0.0 dB", "OUTPUT at mid: %s", disp(e, P_OUTPUT).c_str());
    CHECK(disp(e, P_SYNC) == "ON", "SYNC: %s", disp(e, P_SYNC).c_str());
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
    setp(e, P_SYNC, 0);
    std::vector<float> L, R;
    note(e, 69);
    render(e, sine(40, 0.2, 0.2f), L, R);
    CHECK(std::fabs(frq_dbg_hz(e) - 440) < 2, "A4 sets 440 Hz (%g)", frq_dbg_hz(e));
    setp(e, P_FREQ, 0);
    render(e, sine(40, 0.2, 0.2f), L, R);
    CHECK(std::fabs(frq_dbg_hz(e) - 25) < 1, "FREQ takes it back (%g)", frq_dbg_hz(e));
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
    const double on = through(1), byp = through(0);
    std::printf("  220 Hz: on %+.1f dB; bypassed %+.2f dB\n", on, byp);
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
        midiNotes();
        sound();
        factoryPresets(sine(220, 1.0, 0.3f), 24000, 48000, 1e-3);
        userPresets(frq_dbg_control, P_FM, 7.5f, P_SYNC, 0);
        stateRoundTrip(frq_dbg_control, P_FREQ, 7.25f, P_SYNC, 0);
    }
    return finish();
}
