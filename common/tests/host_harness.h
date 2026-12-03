// The series' offline host test harness (from BBD-104's tests/host_test.cpp): a fake VST2 host and the checks every pedal's
// front end must pass (factory presets, user presets through the drawn keyboard, the state round trip, a second thread).
// Include it after the pedal's params.h / presets.h; the pedal's own host_test.cpp adds its sound and readout checks.
// The plugin is built with -DBB_TEST (pedal_plugin.h's pd_dbg_* exports).
#pragma once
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
extern "C" void pd_dbg_tick(AEffect*);
extern "C" void pd_dbg_no_guards(AEffect*);
extern "C" int pd_dbg_presets(AEffect*);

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
// suspend and resume: a circuit rebuilt on a worker (the Analog Spice units) takes its controls at once
static void resume(AEffect* e) { e->dispatcher(e, effMainsChanged, 0, 0, nullptr, 0); e->dispatcher(e, effMainsChanged, 0, 1, nullptr, 0); }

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
[[maybe_unused]] static std::vector<float> click(double secs, double fs = 48000)
{
    std::vector<float> x((size_t)(secs * fs), 0);
    for (int i = 0; i < 48; ++i) x[(size_t)(0.1 * fs) + (size_t)i] = 0.5f * (float)std::sin(M_PI * i / 48.0);
    return x;
}
[[maybe_unused]] static double echoAt(const std::vector<float>& y, double fs = 48000) // the strongest echo after the click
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
static void press(AEffect* e, int i) { setp(e, i, 1); pd_dbg_tick(e); setp(e, i, 0); }
static void type(AEffect* e, const char* s)
{
    for (; *s; ++s)
    {
        int k = -1;
        if (*s == ' ') k = (int)sizeof kKbChars - 1;
        else for (int j = 0; kKbChars[j]; ++j) if (kKbChars[j] == (*s >= 'a' && *s <= 'z' ? *s - 32 : *s)) k = j;
        pd_dbg_no_guards(e);
        press(e, kKbFirst + k);
    }
}


// ---- the tests every pedal runs -----------------------------------------------------------------------------------------
// control(e, i): the circuit's value of parameter i (the pedal's own export), to see that values reach it.
typedef float (*ControlFn)(AEffect*, int);

// Each factory preset renders finite and audible, and is listed under its name. input: what to play through it.
static void factoryPresets(const std::vector<float>& input, size_t from, size_t to, double minRms)
{
    for (int p = 0; p < kFactory; ++p)
    {
        AEffect* e = open();
        e->dispatcher(e, effSetProgram, 0, p, nullptr, 0);
        std::vector<float> L, R;
        render(e, input, L, R);
        CHECK(sane(L) && sane(R), "preset %s not finite or too loud", kFactoryPresets[p].name);
        const double level = rms(L, from, to);
        CHECK(level > minRms, "preset %s: too quiet (%.5f)", kFactoryPresets[p].name, level);
        CHECK(progName(e, p) == kFactoryPresets[p].name, "program name %d: %s", p, progName(e, p).c_str());
        close(e);
    }
}

// SAVE through the drawn keyboard, a second instance seeing and loading it, DELETE, CANCEL, DELETE on a factory preset.
// fl / fv: a continuous parameter and a value; sw / sv: a switch and a position (both preset parameters).
static void userPresets(ControlFn control, int fl, float fv, int sw, int sv)
{
    const char* pf0 = std::getenv("MPC_PLUGIN_FOLDER");
    const std::string marked = pf0 ? std::string(pf0) + "/Presets/000-Marked.xpl" : "";
    if (pf0) if (std::FILE* w = std::fopen(marked.c_str(), "wb")) { std::fputs("<PLUGIN file=\"@LIBRARY@\"/>", w); std::fclose(w); }
    AEffect* e = open();
    if (pf0) // a hand-copied factory file: the plugin fills in its library's path at load
    {
        std::string text;
        if (std::FILE* x = std::fopen(marked.c_str(), "rb")) { char buf[512]; size_t n; while ((n = std::fread(buf, 1, sizeof buf, x)) > 0) text.append(buf, n); std::fclose(x); }
        CHECK(!text.empty() && text.find("@LIBRARY@") == std::string::npos, "factory preset retargeted at load: %s", text.c_str());
        std::remove(marked.c_str());
    }
    pd_dbg_no_guards(e);
    const int before = pd_dbg_presets(e);
    setp(e, fl, fv);
    setp(e, sw, (float)sv);
    press(e, kFavAdd);
    pd_dbg_tick(e);
    CHECK(std::lround(e->getParameter(e, kKbOpen)) == 1, "SAVE opens the keyboard");
    for (int i = 0; i < 4; ++i) { pd_dbg_no_guards(e); press(e, kKbFirst + kKbCount - 4); } // delete "Init"
    type(e, "my sound");
    CHECK(disp(e, kFavName) == "My Sound_", "typed name %s", disp(e, kFavName).c_str());
    pd_dbg_no_guards(e);
    press(e, kKbFirst + kKbCount - 1); // SAVE
    pd_dbg_tick(e);
    CHECK(pd_dbg_presets(e) == before + 1, "one more user preset (%d)", pd_dbg_presets(e));
    CHECK(progName(e, kFactory + before) == (before < 9 ? "U0" : "U") + std::to_string(before + 1) + " My Sound", "program name %s", progName(e, kFactory + before).c_str());
    CHECK(std::lround(e->getParameter(e, kKbOpen)) == 0, "SAVE closes the keyboard");
    if (const char* pf = std::getenv("MPC_PLUGIN_FOLDER")) // the MPC preset file, in the MPC's user-preset folder and mirrored into Presets/
    {
        const std::string plug = pf, name = plug.substr(plug.rfind('/') + 1), drive = plug.substr(0, plug.rfind('/', plug.rfind('/') - 1));
        const std::string file = drive + "/MPC Documents/Plugin Presets/Insert Effects/" + name + "/My Sound.xpl";
        std::FILE* x = std::fopen(file.c_str(), "rb");
        std::string text;
        if (x) { char buf[8192]; size_t n; while ((n = std::fread(buf, 1, sizeof buf, x)) > 0) text.append(buf, n); std::fclose(x); }
        CHECK(text.find("<pluginstate>") != std::string::npos && text.find("<state64>") != std::string::npos &&
              text.find("isInstrument=\"0\"") != std::string::npos && text.find("<preset>My Sound</preset>") != std::string::npos,
              "SAVE writes the MPC preset file %s", file.c_str());
        std::FILE* m = std::fopen((plug + "/Presets/100-User-My Sound.xpl").c_str(), "rb");
        CHECK(m != nullptr, "the user preset is mirrored into Presets/ for the MPC's picker");
        if (m) std::fclose(m);
    }
    AEffect* f = open();
    pd_dbg_tick(f);
    CHECK(progName(f, kFactory + before).find("My Sound") != std::string::npos, "the second instance lists it: %s", progName(f, kFactory + before).c_str());
    f->dispatcher(f, effSetProgram, 0, 1, nullptr, 0);
    f->dispatcher(f, effSetProgram, 0, kFactory + before, nullptr, 0);
    {
        std::vector<float> L, R;
        render(f, std::vector<float>(256, 0), L, R);
    }
    CHECK(std::fabs(control(f, fl) - fv) < 1e-3 && std::lround(control(f, sw)) == sv, "the user preset loads (%g, %g)", control(f, fl), control(f, sw));
    pd_dbg_no_guards(f);
    press(f, kFavDel);
    pd_dbg_tick(f);
    CHECK(pd_dbg_presets(f) == before, "deleted (%d left)", pd_dbg_presets(f));
    CHECK(progName(f, kFactory + before).find("--") != std::string::npos, "the slot is free: %s", progName(f, kFactory + before).c_str());
    if (const char* pf = std::getenv("MPC_PLUGIN_FOLDER"))
    {
        std::FILE* m = std::fopen((std::string(pf) + "/Presets/100-User-My Sound.xpl").c_str(), "rb");
        CHECK(m == nullptr, "DELETE removes its copy in Presets/");
        if (m) std::fclose(m);
    }
    pd_dbg_tick(e);
    CHECK(pd_dbg_presets(e) == before, "the first instance sees the delete");
    pd_dbg_no_guards(e);
    press(e, kFavAdd);
    pd_dbg_no_guards(e);
    press(e, kKbFirst + kKbCount - 2); // CANCEL
    pd_dbg_tick(e);
    CHECK(pd_dbg_presets(e) == before && std::lround(e->getParameter(e, kKbOpen)) == 0, "CANCEL");
    e->dispatcher(e, effSetProgram, 0, 2, nullptr, 0);
    pd_dbg_no_guards(e);
    press(e, kFavDel);
    pd_dbg_tick(e);
    CHECK(pd_dbg_presets(e) == before, "DELETE on a factory preset");
    close(f);
    close(e);
}

// The state round trip (values reach the circuit, the keyboard stays shut, the host's re-pick is ignored), damaged states.
static void stateRoundTrip(ControlFn control, int fl, float fv, int sw, int sv)
{
    AEffect* e = open();
    setp(e, fl, fv);
    setp(e, sw, (float)sv);
    setp(e, kKbOpen, 1);
    const std::vector<uint8_t> c = chunk(e);
    CHECK(c.size() > 8, "a chunk");
    AEffect* f = open();
    CHECK(setChunk(f, c) == 1, "the chunk loads");
    std::vector<float> L, R;
    render(f, std::vector<float>(512, 0), L, R);
    CHECK(std::fabs(control(f, fl) - fv) < 1e-4 && std::lround(control(f, sw)) == sv, "restored values (%g, %g)", control(f, fl), control(f, sw));
    pd_dbg_tick(f);
    CHECK(std::lround(f->getParameter(f, kKbOpen)) == 0, "a restored project does not open the keyboard");
    f->dispatcher(f, effSetProgram, 0, 3 % kFactory, nullptr, 0);
    CHECK(std::fabs(control(f, fl) - fv) < 1e-4, "re-pick after a load ignored");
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

// Parameter changes, readouts, state and program calls from a second thread while audio runs (run under TSan too).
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
            pd_dbg_tick(e);
        }
    });
    std::vector<float> L, R;
    for (int k = 0; k < 40; ++k) render(e, sine(300, 0.05), L, R);
    stop.store(true);
    t.join();
    double peak = 0;
    bool finite = true;
    for (float v : L) { finite = finite && std::isfinite(v); peak = std::max(peak, (double)std::fabs(v)); }
    CHECK(finite && peak < 32, "audio while another thread edits (finite %d, peak %.2f)", finite, peak); // random values reach +12 dB trims
    close(e);
}

static int finish()
{
    if (g_fail) { std::printf("%d FAILED, %d passed\n", g_fail, g_ok); return 1; }
    std::printf("OK (%d checks)\n", g_ok);
    return 0;
}
