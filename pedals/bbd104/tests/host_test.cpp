// Offline host test for the front end (src/Bbd104Plugin.cpp) with the real circuit, under ASan/UBSan (and the thread part
// under TSan): tests/run.sh. A fake VST2 host drives it:
//   identity, the parameter table and defaults reaching the circuit, parameter 0's nudge, switch stepping;
//   sound through the plugin (dry at unity, the echo where TIME says), in-place buffers, block sizes, sample rates;
//   the factory presets (each renders finite and audible), user presets: SAVE through the drawn keyboard, a second
//   instance seeing it, DELETE, the program names; the state round trip and damaged states;
//   TAP TEMPO, TIME SYNC to the host's tempo, the MF-104M's MIDI controllers; and calls from a second thread while audio runs.
// Prints OK at the end, or the failures and exits 1.
#include "mpc_vst2_abi.h"
#include "params.h"
#include "presets.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <string>
#include <thread>
#include <vector>

extern "C" AEffect* VSTPluginMain(audioMasterCallback);
extern "C" double bb_dbg_clock(AEffect*);
extern "C" double bb_dbg_delay(AEffect*);
extern "C" float bb_dbg_control(AEffect*, int);
extern "C" void bb_dbg_tick(AEffect*);
extern "C" void bb_dbg_no_guards(AEffect*);
extern "C" int bb_dbg_presets(AEffect*);

static int g_fail = 0, g_ok = 0;
static VstTimeInfo g_time;
static bool g_timeValid = false;

static VstIntPtr host(AEffect*, VstInt32 op, VstInt32, VstIntPtr, void*, float)
{
    if (op == audioMasterVersion) return 2400;
    if (op == audioMasterGetTime) return g_timeValid ? (VstIntPtr)&g_time : 0;
    return 0;
}

#define CHECK(c, ...) \
    do { if (c) ++g_ok; else { ++g_fail; std::printf("  FAIL line %d: ", __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

static AEffect* open(float rate = 48000.f, int block = 256)
{
    AEffect* e = VSTPluginMain(host);
    e->dispatcher(e, effOpen, 0, 0, nullptr, 0);
    e->dispatcher(e, effSetSampleRate, 0, 0, nullptr, rate);
    e->dispatcher(e, effSetBlockSize, 0, block, nullptr, 0);
    e->dispatcher(e, effMainsChanged, 0, 1, nullptr, 0);
    return e;
}
static void close(AEffect* e) { e->dispatcher(e, effMainsChanged, 0, 0, nullptr, 0); e->dispatcher(e, effClose, 0, 0, nullptr, 0); }

static float norm(int i, float plain)
{
    const param_t& p = PARAMS[i];
    return p.nopts ? plain / (float)(p.nopts - 1) : (plain - p.min) / (p.max - p.min);
}
static void setp(AEffect* e, int i, float plain) { e->setParameter(e, i, i < NPARAMS ? norm(i, plain) : plain); }

struct Cc { long at; int cc, v; };

// Renders mono input x (both inputs) in blocks; returns L and R. inPlace: the outputs are the input buffers.
static void render(AEffect* e, const std::vector<float>& x, std::vector<float>& L, std::vector<float>& R, int block = 256,
                   bool inPlace = false, std::vector<Cc> ccs = {})
{
    L.assign(x.size(), 0);
    R.assign(x.size(), 0);
    std::vector<float> a((size_t)block), b((size_t)block), c((size_t)block), d((size_t)block);
    size_t next = 0;
    for (size_t p = 0; p < x.size(); p += (size_t)block)
    {
        const int n = (int)std::min<size_t>((size_t)block, x.size() - p);
        std::vector<VstMidiEvent> me;
        while (next < ccs.size() && ccs[next].at < (long)(p + (size_t)n))
        {
            VstMidiEvent m;
            std::memset(&m, 0, sizeof m);
            m.type = kVstMidiType; m.byteSize = sizeof m;
            m.deltaFrames = (VstInt32)std::max<long>(0, ccs[next].at - (long)p);
            m.midiData[0] = (char)0xB0; m.midiData[1] = (char)ccs[next].cc; m.midiData[2] = (char)ccs[next].v;
            me.push_back(m); ++next;
        }
        if (!me.empty())
        {
            std::vector<char> raw(sizeof(VstEvents) + sizeof(VstEvent*) * (me.size() + 1));
            VstEvents* evs = reinterpret_cast<VstEvents*>(raw.data());
            evs->numEvents = (VstInt32)me.size(); evs->reserved = 0;
            for (size_t k = 0; k < me.size(); k++) evs->events[k] = reinterpret_cast<VstEvent*>(&me[k]);
            e->dispatcher(e, effProcessEvents, 0, 0, evs, 0);
        }
        std::copy(x.begin() + (long)p, x.begin() + (long)p + n, a.begin());
        std::copy(x.begin() + (long)p, x.begin() + (long)p + n, b.begin());
        float* in[2] = {a.data(), b.data()};
        float* out[2] = {inPlace ? a.data() : c.data(), inPlace ? b.data() : d.data()};
        e->processReplacing(e, in, out, n);
        std::copy(out[0], out[0] + n, L.begin() + (long)p);
        std::copy(out[1], out[1] + n, R.begin() + (long)p);
        if (g_timeValid) { g_time.samplePos += n; g_time.ppqPos += n / g_time.sampleRate * g_time.tempo / 60.0; }
    }
}

static double rms(const std::vector<float>& x, size_t a, size_t b)
{
    b = std::min(b, x.size());
    double s = 0;
    for (size_t i = a; i < b; ++i) s += (double)x[i] * x[i];
    return b > a ? std::sqrt(s / (double)(b - a)) : 0;
}
static bool sane(const std::vector<float>& x)
{
    for (float v : x) if (!std::isfinite(v) || std::fabs(v) > 8) return false;
    return true;
}
static std::vector<float> sine(double hz, double secs, float amp = 0.3f, double fs = 48000)
{
    std::vector<float> x((size_t)(secs * fs));
    for (size_t i = 0; i < x.size(); ++i) x[i] = amp * (float)std::sin(2 * M_PI * hz * (double)i / fs);
    return x;
}
static std::vector<float> click(double secs, double fs = 48000)
{
    std::vector<float> x((size_t)(secs * fs), 0);
    for (int i = 0; i < 48; ++i) x[(size_t)(0.1 * fs) + (size_t)i] = 0.5f * (float)std::sin(M_PI * i / 48.0);
    return x;
}
static double echoAt(const std::vector<float>& y, double fs = 48000) // the strongest echo after the click
{
    size_t best = 0;
    double peak = 0;
    for (size_t i = (size_t)(0.115 * fs); i < y.size(); ++i)
        if (std::fabs(y[i]) > peak) peak = std::fabs(y[i]), best = i;
    return (double)best / fs - 0.1005;
}
static std::string disp(AEffect* e, int i) { char b[128] = {0}; e->dispatcher(e, effGetParamDisplay, i, 0, b, 0); return b; }
static std::string progName(AEffect* e, int i) { char b[64] = {0}; e->dispatcher(e, effGetProgramNameIndexed, i, 0, b, 0); return b; }
static std::vector<uint8_t> chunk(AEffect* e)
{
    void* p = nullptr;
    const VstIntPtr n = e->dispatcher(e, effGetChunk, 0, 0, &p, 0);
    return n > 0 && p ? std::vector<uint8_t>((uint8_t*)p, (uint8_t*)p + n) : std::vector<uint8_t>();
}
static VstIntPtr setChunk(AEffect* e, std::vector<uint8_t> c)
{
    uint8_t* p = (uint8_t*)std::malloc(c.size() ? c.size() : 1);
    if (!c.empty()) std::memcpy(p, c.data(), c.size());
    const VstIntPtr r = e->dispatcher(e, effSetChunk, 0, (VstIntPtr)c.size(), p, 0);
    std::free(p);
    return r;
}
static void press(AEffect* e, int i) { setp(e, i, 1); bb_dbg_tick(e); setp(e, i, 0); }
static void type(AEffect* e, const char* s)
{
    for (; *s; ++s)
    {
        int k = -1;
        if (*s == ' ') k = (int)sizeof kKbChars - 1;
        else for (int j = 0; kKbChars[j]; ++j) if (kKbChars[j] == (*s >= 'a' && *s <= 'z' ? *s - 32 : *s)) k = j;
        bb_dbg_no_guards(e);
        press(e, kKbFirst + k);
    }
}

static void basics()
{
    AEffect* e = open();
    char b[64] = {0};
    e->dispatcher(e, effGetEffectName, 0, 0, b, 0);
    CHECK(!std::strcmp(b, "BBD-104 Analog Delay"), "name %s", b);
    CHECK(e->uniqueID == 0x42313034, "uid %x", e->uniqueID);
    CHECK(e->numParams == NTOTAL && e->numInputs == 2 && e->numOutputs == 2, "params %d in %d out %d", e->numParams, e->numInputs, e->numOutputs);
    CHECK(e->numPrograms == kFactory + kFavSlots, "programs %d", e->numPrograms);
    CHECK(!(e->flags & effFlagsIsSynth), "an effect, not a synth");
    for (int i = 0; i < NPARAMS; ++i)
        if (i != 15) CHECK(std::fabs(bb_dbg_control(e, i) - (PARAMS[i].nopts ? std::lround(PARAMS[i].def * (PARAMS[i].nopts - 1)) : PARAMS[i].min + PARAMS[i].def * (PARAMS[i].max - PARAMS[i].min))) < 1e-4,
                           "default of %s does not reach the circuit (%g)", PARAMS[i].key, bb_dbg_control(e, i));
    CHECK(disp(e, P_TIME) == "100 ms", "TIME readout at 4: %s", disp(e, P_TIME).c_str());
    setp(e, P_RANGE, 1);
    std::vector<float> L, R;
    render(e, std::vector<float>(512, 0), L, R);
    CHECK(disp(e, P_TIME) == "201 ms", "TIME readout LONG: %s", disp(e, P_TIME).c_str());
    CHECK(disp(e, P_LFO_RATE) == "0.79 Hz", "RATE readout: %s", disp(e, P_LFO_RATE).c_str());
    // a switch steps one position per Q-Link tick, whichever way it moves
    setp(e, P_LFO_WAVE, 0);
    e->setParameter(e, P_LFO_WAVE, 0.02f);
    CHECK(std::lround(e->getParameter(e, P_LFO_WAVE) * 6) == 1, "wave tick up landed at %g", e->getParameter(e, P_LFO_WAVE) * 6);
    e->setParameter(e, P_LFO_WAVE, 0.17f); // up again: 2
    CHECK(std::lround(e->getParameter(e, P_LFO_WAVE) * 6) == 2, "wave second tick up landed at %g", e->getParameter(e, P_LFO_WAVE) * 6);
    e->setParameter(e, P_LFO_WAVE, 0.32f); // a tick down from 2 (0.333): 1
    CHECK(std::lround(e->getParameter(e, P_LFO_WAVE) * 6) == 1, "wave tick down landed at %g", e->getParameter(e, P_LFO_WAVE) * 6);
    // parameter 0 nudged and back (the MPC on every prepare): TIME ends where it was
    const float t0 = e->getParameter(e, 0);
    e->setParameter(e, 0, 1.0f);
    e->setParameter(e, 0, t0);
    render(e, std::vector<float>(512, 0), L, R);
    CHECK(std::fabs(bb_dbg_control(e, 0) - 4) < 1e-3, "TIME after the nudge %g", bb_dbg_control(e, 0));
    close(e);
}

static void sound()
{
    // dry at unity (MIX 0), both blocks sizes, in place
    for (int inPlace = 0; inPlace < 2; ++inPlace)
        for (int block : {32, 256, 1024})
        {
            AEffect* e = open(48000, block);
            setp(e, P_MIX, 0);
            std::vector<float> x = sine(440, 1.0), L, R;
            render(e, x, L, R, block, inPlace);
            const double g = rms(L, 24000, x.size()) / rms(x, 24000, x.size());
            CHECK(std::fabs(20 * std::log10(g)) < 0.5 && sane(L) && sane(R), "dry %+.2f dB (block %d, in place %d)", 20 * std::log10(g), block, inPlace);
            close(e);
        }
    // the echo where TIME says, at several rates
    for (float rate : {44100.f, 48000.f, 96000.f})
    {
        AEffect* e = open(rate);
        setp(e, P_MIX, 10);
        setp(e, P_FEEDBACK, 0);
        setp(e, P_TIME, 5);
        std::vector<float> L, R;
        render(e, click(1.0, rate), L, R);
        const double t = echoAt(L, rate), want = 0.040 * std::pow(10.0, 0.5);
        CHECK(std::fabs(t - want) < 0.03 * want, "echo at %.1f ms, want %.1f (%.0f Hz)", t * 1e3, want * 1e3, rate);
        close(e);
    }
    // SPLIT: right = the delay out only
    {
        AEffect* e = open();
        setp(e, P_OUT_MODE, 1);
        setp(e, P_FEEDBACK, 0);
        setp(e, P_TIME, 5);
        std::vector<float> L, R;
        render(e, click(0.6), L, R);
        CHECK(std::fabs(R[(size_t)(0.1 * 48000) + 24]) < 0.01 && std::fabs(L[(size_t)(0.1 * 48000) + 24]) > 0.1, "SPLIT: dry on L only");
        CHECK(std::fabs(echoAt(R) - 0.1265) < 0.005, "SPLIT: echo on R at %.1f ms", echoAt(R) * 1e3);
        close(e);
    }
    // EFFECT off: the input untouched
    {
        AEffect* e = open();
        setp(e, P_EFFECT, 0);
        std::vector<float> x = sine(300, 0.5), L, R;
        render(e, x, L, R);
        double err = 0;
        for (size_t i = 12000; i < x.size(); ++i) err = std::max(err, (double)std::fabs(L[i] - x[i]));
        CHECK(err < 1e-3, "bypassed output differs from the input by %g", err);
        close(e);
    }
}

static void factory()
{
    std::vector<double> levels;
    for (int p = 0; p < kFactory; ++p)
    {
        AEffect* e = open();
        e->dispatcher(e, effSetProgram, 0, p, nullptr, 0);
        std::vector<float> x = sine(220, 3.0, 0.3f), L, R;
        for (size_t i = 24000; i < x.size(); ++i) x[i] = 0; // a half-second note, then the tail
        render(e, x, L, R);
        const double tail = rms(L, 24000, 24000 + 36000); // the echoes after the note
        levels.push_back(tail);
        CHECK(sane(L) && sane(R), "preset %s not finite or too loud", kFactoryPresets[p].name);
        CHECK(tail > 1e-3, "preset %s: no echo (%.5f)", kFactoryPresets[p].name, tail);
        CHECK(progName(e, p) == kFactoryPresets[p].name, "program name %d: %s", p, progName(e, p).c_str());
        close(e);
    }
}

static void userPresets(const char* dir)
{
    (void)dir;
    AEffect* e = open();
    bb_dbg_no_guards(e);
    const int before = bb_dbg_presets(e);
    setp(e, P_FEEDBACK, 7.5f);
    setp(e, P_LFO_WAVE, 3);
    press(e, kFavAdd);
    bb_dbg_tick(e);
    CHECK(std::lround(e->getParameter(e, kKbOpen)) == 1, "SAVE opens the keyboard");
    // the keyboard starts with the picked preset's name ("Init"): delete it and type a new one
    for (int i = 0; i < 4; ++i) { bb_dbg_no_guards(e); press(e, kKbFirst + kKbCount - 4); }
    type(e, "my echo");
    CHECK(disp(e, kFavName) == "My Echo_", "typed name %s", disp(e, kFavName).c_str());
    bb_dbg_no_guards(e);
    press(e, kKbFirst + kKbCount - 1); // SAVE
    bb_dbg_tick(e);
    CHECK(bb_dbg_presets(e) == before + 1, "one more user preset (%d)", bb_dbg_presets(e));
    CHECK(progName(e, kFactory + before) == (before < 9 ? "U0" : "U") + std::to_string(before + 1) + " My Echo", "program name %s", progName(e, kFactory + before).c_str());
    CHECK(std::lround(e->getParameter(e, kKbOpen)) == 0, "SAVE closes the keyboard");
    // another instance sees it, and loads it
    AEffect* f = open();
    bb_dbg_tick(f);
    CHECK(progName(f, kFactory + before).find("My Echo") != std::string::npos, "the second instance lists it: %s", progName(f, kFactory + before).c_str());
    f->dispatcher(f, effSetProgram, 0, 1, nullptr, 0); // something else first
    f->dispatcher(f, effSetProgram, 0, kFactory + before, nullptr, 0);
    {
        std::vector<float> L, R;
        render(f, std::vector<float>(256, 0), L, R);
    }
    CHECK(std::fabs(bb_dbg_control(f, P_FEEDBACK) - 7.5f) < 1e-3 && bb_dbg_control(f, P_LFO_WAVE) == 3, "the user preset loads (%g, %g)",
          bb_dbg_control(f, P_FEEDBACK), bb_dbg_control(f, P_LFO_WAVE));
    // DELETE it there
    bb_dbg_no_guards(f);
    press(f, kFavDel);
    bb_dbg_tick(f);
    CHECK(bb_dbg_presets(f) == before, "deleted (%d left)", bb_dbg_presets(f));
    CHECK(progName(f, kFactory + before).find("--") != std::string::npos, "the slot is free: %s", progName(f, kFactory + before).c_str());
    bb_dbg_tick(e);
    CHECK(bb_dbg_presets(e) == before, "the first instance sees the delete");
    // CANCEL saves nothing
    bb_dbg_no_guards(e);
    press(e, kFavAdd);
    bb_dbg_no_guards(e);
    press(e, kKbFirst + kKbCount - 2);
    bb_dbg_tick(e);
    CHECK(bb_dbg_presets(e) == before && std::lround(e->getParameter(e, kKbOpen)) == 0, "CANCEL");
    // DELETE on a factory preset does nothing
    e->dispatcher(e, effSetProgram, 0, 2, nullptr, 0);
    bb_dbg_no_guards(e);
    press(e, kFavDel);
    bb_dbg_tick(e);
    CHECK(bb_dbg_presets(e) == before, "DELETE on a factory preset");
    close(f);
    close(e);
}

static void state()
{
    AEffect* e = open();
    setp(e, P_TIME, 7.25f);
    setp(e, P_RANGE, 1);
    setp(e, P_LFO_WAVE, 5);
    setp(e, P_OUTPUT, 3.5f);
    setp(e, kKbOpen, 1);
    const std::vector<uint8_t> c = chunk(e);
    CHECK(c.size() > 8, "a chunk");
    AEffect* f = open();
    CHECK(setChunk(f, c) == 1, "the chunk loads");
    std::vector<float> L, R;
    render(f, std::vector<float>(512, 0), L, R);
    CHECK(std::fabs(bb_dbg_control(f, P_TIME) - 7.25f) < 1e-4 && bb_dbg_control(f, P_RANGE) == 1 && bb_dbg_control(f, P_LFO_WAVE) == 5 &&
          std::fabs(bb_dbg_control(f, P_OUTPUT) - 3.5f) < 1e-4, "restored values");
    bb_dbg_tick(f);
    CHECK(std::lround(f->getParameter(f, kKbOpen)) == 0, "a restored project does not open the keyboard");
    // the host re-picks the saved program right after: ignored
    f->dispatcher(f, effSetProgram, 0, 3, nullptr, 0);
    CHECK(std::fabs(bb_dbg_control(f, P_TIME) - 7.25f) < 1e-4, "re-pick after a load ignored");
    // damaged chunks: refused or harmless
    std::mt19937 rng(7);
    for (int k = 0; k < 200; ++k)
    {
        std::vector<uint8_t> d = c;
        for (int j = 0; j < 6; ++j) d[rng() % d.size()] = (uint8_t)rng();
        d.resize(rng() % (d.size() + 1));
        setChunk(f, d);
    }
    render(f, sine(200, 0.3), L, R);
    CHECK(sane(L), "after damaged chunks");
    close(f);
    close(e);
}

static void tapSyncMidi()
{
    // TAP TEMPO: three taps 300 ms apart set the delay
    {
        AEffect* e = open();
        std::vector<float> L, R, gap(14400, 0);
        for (int i = 0; i < 4; ++i) { bb_dbg_no_guards(e); setp(e, kTap, 1); render(e, std::vector<float>(256, 0), L, R); bb_dbg_tick(e); setp(e, kTap, 0); render(e, gap, L, R); }
        render(e, std::vector<float>(48000, 0), L, R);
        CHECK(std::fabs(bb_dbg_delay(e) - 0.3 - 256 / 48000.0) < 0.004, "tapped delay %.1f ms", bb_dbg_delay(e) * 1e3);
        CHECK(disp(e, P_TIME).rfind("TAP", 0) == 0, "TIME readout after taps: %s", disp(e, P_TIME).c_str());
        setp(e, P_TIME, 2); // the knob takes it back
        render(e, std::vector<float>(48000, 0), L, R);
        CHECK(std::fabs(bb_dbg_delay(e) - 0.040 * std::pow(10.0, 0.2)) < 0.002, "after turning TIME %.1f ms", bb_dbg_delay(e) * 1e3);
        close(e);
    }
    // TIME SYNC: 1/8 at the host's 100 BPM = 300 ms
    {
        std::memset(&g_time, 0, sizeof g_time);
        g_time.sampleRate = 48000; g_time.tempo = 100; g_time.flags = kVstTempoValid | kVstPpqPosValid | kVstTransportPlaying;
        g_timeValid = true;
        AEffect* e = open();
        setp(e, P_TIME_SYNC, 1);
        setp(e, P_TIME_DIV, 5);
        std::vector<float> L, R;
        render(e, std::vector<float>(48000, 0), L, R);
        CHECK(std::fabs(bb_dbg_delay(e) - 0.3) < 0.003, "synced delay %.1f ms", bb_dbg_delay(e) * 1e3);
        CHECK(disp(e, P_TIME) == "SYNC 1/8", "readout %s", disp(e, P_TIME).c_str());
        close(e);
        g_timeValid = false;
    }
    // MIDI: CC 12 (TIME, 14-bit with 44), 86 range, 102 wave, 80 bypass
    {
        AEffect* e = open();
        std::vector<float> L, R;
        render(e, std::vector<float>(4096, 0), L, R, 256, false, {{10, 12, 64}, {11, 44, 0}, {20, 86, 0}, {30, 102, 40}, {40, 80, 10}});
        CHECK(std::fabs(bb_dbg_control(e, P_TIME) - 64 * 128 / 16383.0f * 10) < 0.01, "CC 12/44 time %g", bb_dbg_control(e, P_TIME));
        CHECK(bb_dbg_control(e, P_RANGE) == 1 && bb_dbg_control(e, P_LFO_WAVE) == 2 && bb_dbg_control(e, P_EFFECT) == 0, "CC 86/102/80");
        close(e);
    }
}

static void threads()
{
    AEffect* e = open();
    std::atomic<bool> stop{false};
    std::thread t([&] {
        std::mt19937 rng(3);
        while (!stop.load())
        {
            const int i = (int)(rng() % NPARAMS);
            e->setParameter(e, i, (float)(rng() % 1000) / 999.0f);
            char b[64];
            e->dispatcher(e, effGetParamDisplay, (int)(rng() % NTOTAL), 0, b, 0);
            if (rng() % 50 == 0) { std::vector<uint8_t> c = chunk(e); setChunk(e, c); }
            if (rng() % 20 == 0) e->dispatcher(e, effSetProgram, 0, (VstIntPtr)(rng() % kFactory), nullptr, 0);
            bb_dbg_tick(e);
        }
    });
    std::vector<float> L, R;
    for (int k = 0; k < 40; ++k) render(e, sine(300, 0.05), L, R);
    stop.store(true);
    t.join();
    CHECK(sane(L), "audio while another thread edits");
    close(e);
}

int main(int argc, char** argv)
{
    const std::string what = argc > 1 ? argv[1] : "all";
    if (what == "threads") { threads(); }
    else
    {
        basics();
        sound();
        factory();
        userPresets(argc > 2 ? argv[2] : ".");
        state();
        tapSyncMidi();
    }
    if (g_fail) { std::printf("%d FAILED, %d passed\n", g_fail, g_ok); return 1; }
    std::printf("OK (%d checks)\n", g_ok);
    return 0;
}
