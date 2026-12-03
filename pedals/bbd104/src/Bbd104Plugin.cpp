// BBD-104: the native MPC front end (MPC Plugin SDK framework, mpc::Plugin) around the circuit model (src/engine.h).
//
// Threads: the circuit belongs to the audio thread. parameterChanged() (any thread) only settles the value and sets a
// pending bit; process() hands pending values to the circuit at the start of the block. The audio thread takes no lock.
// A worker thread does what the presets need: the preset file, releasing the momentary buttons, telling the host.
//
// Presets: the PRESET menu (VST programs) lists the factory presets (vst/presets.json), then kFavSlots user presets
// ("U01 <name>", src/user_presets.h). SAVE opens the drawn keyboard (kb_open = 1) with the picked preset's name, and its
// SAVE key stores the sound as it was when the keyboard opened: over the user preset of that name, else in the first free
// slot. DELETE removes the user preset that is picked. A preset holds the sound: not OUTPUT LEVEL, the EFFECT switch or the
// output routing. The buttons and keys are parameters after the circuit's (tools/local_params.py).
//
// MIDI: the MF-104M's panel controller numbers (its manual's CC table): 7/39 OUTPUT, 12/44 TIME, 13/45 FEEDBACK,
// 14/46 MIX, 15/47 LFO RATE, 16/48 LFO AMOUNT (MSB/LSB), 102 waveform, 86 range, 80 bypass.
#include "mpc_plugin.h"

#include "engine.h"
#include "params.h"
#include "presets.h"
#include "user_presets.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <strings.h>
#include <thread>
#ifdef BB_PROFILE
#include <ctime>
#include <unistd.h>
#endif

#ifndef BB_NAME
#define BB_NAME "BBD-104 Analog Delay"
#endif
#ifndef BB_UID
#define BB_UID 'B', '1', '0', '4' // released identity: never change. The beta build passes its own (build.sh).
#endif
#define BB_FOURCC(...) MPC_FOURCC(__VA_ARGS__)

static_assert(NPARAMS <= 64, "one pending bit per circuit parameter");

namespace {

constexpr int kVersion = 1000; // 1.0.0
constexpr int kLocals = NTOTAL - NPARAMS;
constexpr long long kRepeatMs = 250;  // a button's second report of one tap
constexpr long long kTapRepeatMs = 150; // TAP TEMPO: taps up to 400 BPM
constexpr long long kRepickMs = 2000; // the host picking the saved program again after a state load
constexpr int kStateKeys = 1024;      // a preset's text at most
constexpr int kReportFrames = 1024;   // MIDI controller changes reach the screen at most this often

long long nowMs()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

mpc::PluginInfo makeInfo()
{
    mpc::PluginInfo i;
    i.name = BB_NAME;
    i.vendor = "sd88me";
    i.uniqueId = BB_FOURCC(BB_UID);
    i.version = kVersion;
    i.isInstrument = false;
    i.wantsMidi = true; // the MF-104M's controller numbers
    i.numInputs = 2;
    i.numOutputs = 2;
    return i;
}

} // namespace

class Bbd104Plugin : public mpc::Plugin
{
public:
    Bbd104Plugin() : mpc::Plugin(makeInfo())
    {
        for (int i = 0; i < NPARAMS; ++i)
        {
            const param_t& p = PARAMS[i];
            if (p.nopts)
            {
                const int def = (int)std::lround(p.def * (p.nopts - 1));
                addParam(mpc::choiceParam(p.key, p.name, std::vector<std::string>(p.opts, p.opts + p.nopts), def));
                position_[i].store(def);
            }
            else
                addParam(mpc::floatParam(p.key, p.name, p.min, p.max, p.min + p.def * (p.max - p.min), p.unit, 1));
            lastPos_[i].store(-1.0f);
        }
        for (int i = NPARAMS; i < NTOTAL; ++i)
        {
            const char *key = kLocalKeys[i - NPARAMS], *name = kLocalNames[i - NPARAMS];
            mpc::Param p = i == kKbOpen ? mpc::choiceParam(key, name, {"OFF", "ON"}, 0)
                                        : mpc::intParam(key, name, 0, i == kFavName ? 1023 : 1, 0);
            p.automatable = i == kTap; // TAP may be recorded; the preset plumbing not
            addParam(p);
        }
        for (int i = 0; i < kFactory; ++i) addProgram(kFactoryPresets[i].name, {});
        for (int i = 0; i < kFavSlots; ++i) addProgram("", {});
        // (Not mpc::contentPath(): a function-local static std::string segfaults at dlclose.)
        const std::string folder = mpc::detail::computePluginFolder();
        if (!folder.empty()) user_.open(folder + "/bbd104-presets.dat");
        reloadPresets();
        engine_ = new bbd::Engine();
        for (int i = 0; i < NPARAMS; ++i) toEngine(i);
        engine_->prepare(48000);
        pending_.store(allBits());
    }

    ~Bbd104Plugin() override
    {
        quit_.store(true);
        if (worker_.joinable()) worker_.join();
        delete engine_;
    }

    // Once the host's callback is wired (VSTPluginMain). Not in the offline test, which runs the passes itself.
    void startWorker()
    {
        worker_ = std::thread([this] {
            while (!quit_.load())
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
                tick(false);
            }
        });
    }

    void prepare(double sampleRate, int) override
    {
        if (sampleRate > 1000 && sampleRate != rate_)
        {
            rate_ = sampleRate;
            applyPending();
            engine_->prepare(sampleRate);
        }
    }

    // On resume and after a state load: the line keeps what it holds (the hardware has no clear); the controls jump to
    // their values rather than gliding there.
    void reset() override
    {
        applyPending();
        engine_->settle();
    }

    // ---- audio ---------------------------------------------------------------------------------------------------------
    void process(mpc::ProcessContext& ctx) override
    {
#ifdef BB_PROFILE // ./build.sh profile: how long each call takes, logged to /tmp/bbd104-profile.txt (tick())
        struct timespec t0, t1;
        clock_gettime(CLOCK_MONOTONIC, &t0);
        processImpl(ctx);
        clock_gettime(CLOCK_MONOTONIC, &t1);
        const long long ns = (t1.tv_sec - t0.tv_sec) * 1000000000ll + (t1.tv_nsec - t0.tv_nsec);
        profCalls_.fetch_add(1, std::memory_order_relaxed);
        profFrames_.fetch_add(ctx.numFrames, std::memory_order_relaxed);
        profNs_.fetch_add(ns, std::memory_order_relaxed);
        profRate_.store(rate_, std::memory_order_relaxed);
        long long m = profMax_.load(std::memory_order_relaxed);
        while (ns > m && !profMax_.compare_exchange_weak(m, ns, std::memory_order_relaxed)) {}
        // the block's own budget: a block that took more than its length is a dropout
        if (rate_ > 0 && ns > (long long)(1e9 * ctx.numFrames / rate_)) profOver_.fetch_add(1, std::memory_order_relaxed);
    }

    void processImpl(mpc::ProcessContext& ctx)
    {
#endif
        const int n = ctx.numFrames;
        const float* inL = ctx.numInputs > 0 && ctx.inputs ? ctx.inputs[0] : nullptr;
        const float* inR = ctx.numInputs > 1 && ctx.inputs ? ctx.inputs[1] : inL;
        float* outL = ctx.outputs[0];
        float* outR = ctx.numOutputs > 1 ? ctx.outputs[1] : nullptr;
        for (int i = 0; i < ctx.numMidiEvents; ++i) handleMidi(ctx.midi[i]);
        applyPending();
        if (tapPending_.exchange(false)) engine_->tap(targetLfo());
        const uint32_t cancel = tapCancel_.exchange(0);
        if (cancel & 1) engine_->cancelTap(0);
        if (cancel & 2) engine_->cancelTap(1);
        bbd::HostTime ht;
        ht.valid = ctx.transport.valid && ctx.transport.tempoValid;
        ht.playing = ctx.transport.playing;
        ht.bpm = ctx.transport.bpm;
        ht.ppq = ctx.transport.ppqValid ? ctx.transport.ppqPos : 0.0;
        // in place: the circuit reads each input sample before it writes that output sample (the host's buffers may alias)
        if (!inL)
        {
            std::memset(outL, 0, sizeof(float) * (size_t)n);
            if (outR) std::memset(outR, 0, sizeof(float) * (size_t)n);
            float* r = outR ? outR : scratch(n);
            engine_->process(outL, outL, outL, r, n, ht);
        }
        else
        {
            float* r = outR ? outR : scratch(n);
            engine_->process(inL, inR, outL, r, n, ht);
        }
        tapTime_.store(engine_->tappedTime());
        tapRate_.store(engine_->tappedRate());
        delayMs_.store(engine_->delaySeconds() * 1000.0);
        reportControllers(n);
    }

    // ---- parameters ----------------------------------------------------------------------------------------------------
    void parameterChanged(int index, float plain) override
    {
        if (index >= NPARAMS && index < NTOTAL)
        {
            if (!loading_.load()) pressed(index, plain); // a saved state restores values, it presses nothing
            return;
        }
        if (index < 0 || index >= NPARAMS) return;
        const param_t& p = PARAMS[index];
        float norm = getNormalised(index);
        if (!(norm >= 0.0f && norm <= 1.0f)) // not a number (a damaged chunk): the default
        {
            norm = p.def;
            values_[(size_t)index]->store(norm, std::memory_order_relaxed);
        }
        if (p.nopts) // a switch: settle on a position, which is also what the host reads back
        {
            const int top = p.nopts - 1;
            const float pos = norm * (float)top;
            const float landed = settle(pos, (float)position_[index].load(), lastPos_[index].load());
            const int at = std::min(std::max((int)std::lround(landed), 0), top);
            lastPos_[index].store(pos);
            position_[index].store(at);
            values_[(size_t)index]->store((float)at / (float)top, std::memory_order_relaxed);
        }
        if (index == P_TIME) tapCancel_.fetch_or(1); // turning TIME (or RATE) gives it back to the knob, as the hardware
        if (index == P_LFO_RATE) tapCancel_.fetch_or(2);
        pending_.fetch_or(1ull << index, std::memory_order_release);
    }

    bool formatValue(int index, float plain, std::string& out) override
    {
        char b[48];
        if (index == P_TIME)
        {
            if (std::lround(get(P_TIME_SYNC)) == 1)
                std::snprintf(b, sizeof b, "SYNC %s", bbd::kDivNames[std::min(std::max((int)std::lround(get(P_TIME_DIV)), 0), bbd::kDivs - 1)]);
            else
            {
                const double t = tapTime_.load() > 0 ? delayMs_.load() : bbd::panelTime(plain) * 1000.0 * (std::lround(get(P_RANGE)) ? 2 : 1);
                std::snprintf(b, sizeof b, tapTime_.load() > 0 ? "TAP %.0f ms" : "%.0f ms", t);
            }
            out = b;
            return true;
        }
        if (index == P_LFO_RATE)
        {
            if (std::lround(get(P_LFO_SYNC)) == 1)
                std::snprintf(b, sizeof b, "SYNC %s", bbd::kDivNames[std::min(std::max((int)std::lround(get(P_LFO_DIV)), 0), bbd::kDivs - 1)]);
            else
            {
                const double hz = tapRate_.load() > 0 ? tapRate_.load() : bbd::lfoHz(plain);
                std::snprintf(b, sizeof b, hz < 1 ? "%.2f Hz" : hz < 10 ? "%.1f Hz" : "%.0f Hz", hz);
            }
            out = b;
            return true;
        }
        if (index == kFavName)
        {
            std::lock_guard<std::mutex> g(mutex_);
            out = kbName_ + "_";
            return true;
        }
        if (index >= NPARAMS && index != kKbOpen)
        {
            out.clear();
            return true;
        }
        return false;
    }

    // ---- presets -------------------------------------------------------------------------------------------------------
    std::mutex& namesMutex() { return mutex_; } // the wrapped dispatcher reads program names under it

    // The host picked a program (the wrapped effSetProgram; the framework has already stored it). Picking the one already
    // picked does nothing, nor does the host's re-pick of the saved program right after a state load (the state is the sound).
    void programPicked(int program, int before)
    {
        if (program < 0 || program >= kFactory + kFavSlots || program == before || nowMs() < ignoreUntil_.load()) return;
        std::string state;
        if (program < kFactory)
            state = kFactoryPresets[program].state;
        else
        {
            std::lock_guard<std::mutex> g(mutex_);
            state = names_[(size_t)(program - kFactory)].state;
            if (state.empty()) return; // a free slot
        }
        applyPreset(state);
    }

    // Around a state load (the wrapped effSetChunk).
    void stateLoading(bool on)
    {
        if (on) ignoreUntil_.store(nowMs() + kRepickMs);
        loading_.store(on);
        if (!on)
        {
            kbOpen_.store(false); // a project saved with the keyboard open restores kb_open = 1: close it
            kbDirty_.store(true);
            pending_.store(allBits());
        }
    }

    // One pass of the worker. force: the offline test (look at the file now, update the display now).
    void tick(bool force)
    {
        std::lock_guard<std::mutex> pass(tickMutex_);
        const long long now = nowMs();
        for (int i = 0; i < kLocals; ++i)
            if (release_[i].exchange(false))
            {
                held_[i].store(false);
                push(NPARAMS + i, 0.0f);
            }
        std::vector<Change> changes;
        {
            std::lock_guard<std::mutex> g(mutex_);
            changes.swap(changes_);
        }
        for (const Change& c : changes) change(c);
        if ((force || ++ticks_ % 100 == 0) && changes.empty()) // another instance may have saved
        {
            std::lock_guard<std::mutex> file(UserPresets::lock());
            if (user_.stamp() != stamp_)
            {
                reloadLocked();
                display_ = true;
            }
        }
        const uint64_t bits = notify_.exchange(0); // a preset was picked
        for (int i = 0; i < NPARAMS; ++i)
            if (bits >> i & 1) notifyHostParameterChanged(i);
        if (bits) display_ = true;
        if (kbDirty_.exchange(false)) // the keyboard opened or closed, or the typed name changed
        {
            push(kKbOpen, kbOpen_.load() ? 1.0f : 0.0f);
            counter_ = (counter_ + 1) % 1024; // the host re-reads a text only when its value moves
            push(kFavName, (float)counter_);
            display_ = true;
        }
        // TIME's and RATE's readouts depend on RANGE, SYNC and TAP: re-read them when those change
        const long long sig = std::lround(get(P_RANGE)) | std::lround(get(P_TIME_SYNC)) << 1 | std::lround(get(P_LFO_SYNC)) << 2 |
                              std::lround(get(P_TIME_DIV)) << 3 | std::lround(get(P_LFO_DIV)) << 8 |
                              (long long)(tapTime_.load() > 0 ? std::lround(tapTime_.load() * 1000) + 1 : 0) << 13 |
                              (long long)(tapRate_.load() > 0 ? std::lround(tapRate_.load() * 100) + 1 : 0) << 33;
        if (sig != readoutSig_)
        {
            readoutSig_ = sig;
            display_ = true;
        }
#ifdef BB_PROFILE
        if (force || now - profAt_ >= 2000)
        {
            const long long calls = profCalls_.exchange(0), frames = profFrames_.exchange(0), ns = profNs_.exchange(0),
                            mx = profMax_.exchange(0), over = profOver_.exchange(0);
            const double r = profRate_.load();
            if (calls > 0 && r > 0 && frames > 0)
            {
                const double cpu = 100.0 * (double)ns / (1e9 * (double)frames / r); // percent of one core, real time
                if (FILE* f = std::fopen("/tmp/bbd104-profile.txt", "a"))
                {
                    std::fprintf(f, "pid %d inst %p rate %.0f calls %lld frames/call %.0f cpu %.2f%% avg %.1f us/call worst %.1f us over %lld\n",
                                 (int)getpid(), (void*)this, r, calls, (double)frames / (double)calls, cpu, 1e-3 * (double)ns / (double)calls,
                                 1e-3 * (double)mx, over);
                    std::fclose(f);
                }
            }
            profAt_ = now;
        }
#endif
        // Never periodically: a display update re-lists the programs and closes the PRESET menu.
        if (display_ && (force || now - lastDisplay_ >= 100))
        {
            display_ = false;
            lastDisplay_ = now;
            requestDisplayUpdate();
        }
    }

#ifdef BB_TEST // offline test hooks (tests/host_test.cpp); absent from the plugin builds
    const bbd::Engine& dbgEngine() const { return *engine_; }
    void dbgNoGuards()
    {
        std::lock_guard<std::mutex> g(mutex_);
        std::fill(lastFire_, lastFire_ + kLocals, -kRepeatMs);
        ignoreUntil_.store(0);
    }
    int dbgUserPresets()
    {
        std::lock_guard<std::mutex> g(mutex_);
        int n = 0;
        for (const UserPreset& p : names_) n += p.used() ? 1 : 0;
        return n;
    }
#endif

private:
    struct Change { bool save; int slot; std::string name, state; }; // save: name + state; else delete slot (named name)

    int targetLfo() const { return std::lround(get(P_TAP_TARGET)) == 1 ? 1 : 0; }

    float* scratch(int n)
    {
        if ((int)spare_.size() < n) spare_.resize((size_t)n); // (only a mono host; sized once)
        return spare_.data();
    }

    void toEngine(int i)
    {
        bbd::Controls& c = engine_->c;
        const float v = get(i);
        const int k = (int)std::lround(v);
        switch (i)
        {
        case P_TIME: c.time = v; break;
        case P_FEEDBACK: c.feedback = v; break;
        case P_RANGE: c.range = k; break;
        case P_DRIVE: c.drive = v; break;
        case P_OUTPUT: c.output = v; break;
        case P_MIX: c.mix = v; break;
        case P_LFO_WAVE: c.wave = k; break;
        case P_LFO_RATE: c.lfoRate = v; break;
        case P_LFO_AMOUNT: c.lfoAmount = v; break;
        case P_EFFECT: c.effect = k; break;
        case P_SPILLOVER: c.spillover = k; break;
        case P_TIME_SYNC: c.timeSync = k; break;
        case P_TIME_DIV: c.timeDiv = k; break;
        case P_LFO_SYNC: c.lfoSync = k; break;
        case P_LFO_DIV: c.lfoDiv = k; break;
        case P_OUT_MODE: c.outMode = k; break;
        default: break;
        }
    }

    // Set a value the plugin owns and tell the host, without parameterChanged.
    void push(int index, float plain)
    {
        values_[(size_t)index]->store(param(index).toNormalised(plain), std::memory_order_relaxed);
        notifyHostParameterChanged(index);
    }

    // TAP, a preset button or a key (parameter thread). Momentary: the worker puts it back to 0.
    void pressed(int index, float plain)
    {
        if (index == kFavName || index == kKbOpen) return; // the plugin's own
        const int local = index - NPARAMS;
        if (plain < 0.5f)
        {
            held_[local].store(false);
            return;
        }
        if (held_[local].exchange(true)) return;
        release_[local].store(true);
        std::lock_guard<std::mutex> g(mutex_);
        const long long now = nowMs();
        if (now - lastFire_[local] < (index == kTap ? kTapRepeatMs : kRepeatMs)) return;
        lastFire_[local] = now;
        if (index == kTap)
            tapPending_.store(true);
        else if (index == kFavAdd)
        {
            kbState_ = presetState();
            kbName_ = UserPresets::clean(currentName());
            shift_ = false;
            kbOpen_.store(true);
            kbDirty_.store(true);
        }
        else if (index == kFavDel)
        {
            const int slot = currentProgram() - kFactory;
            if (slot >= 0 && slot < kFavSlots && names_[(size_t)slot].used())
                changes_.push_back({false, slot, names_[(size_t)slot].name, ""});
        }
        else if (index >= kKbFirst && index < kKbFirst + kKbCount && kbOpen_.load())
            key(index - kKbFirst);
    }

    void key(int k) // mutex_ held
    {
        const int chars = (int)sizeof kKbChars - 1;
        if (k <= chars) // a character or space
        {
            if ((int)kbName_.size() >= kFavNameMax) return;
            char c = k < chars ? kKbChars[k] : ' ';
            if (c >= 'A' && c <= 'Z')
            {
                const bool capital = kbName_.empty() || kbName_.back() == ' '; // SHIFT flips the next letter
                if (capital == shift_) c = (char)(c - 'A' + 'a');
                shift_ = false;
            }
            kbName_ += c;
        }
        else if (k == chars + 1) { if (!kbName_.empty()) kbName_.pop_back(); }
        else if (k == chars + 2) shift_ = !shift_;
        else if (k == chars + 3) kbOpen_.store(false); // CANCEL
        else if (k == chars + 4)                       // SAVE
        {
            std::string name = kbName_;
            while (!name.empty() && name.back() == ' ') name.pop_back();
            if (name.empty()) name = "User";
            changes_.push_back({true, -1, name, kbState_});
            kbOpen_.store(false);
        }
        kbDirty_.store(true);
    }

    void change(const Change& c) // worker
    {
        std::lock_guard<std::mutex> file(UserPresets::lock());
        user_.load();
        int slot = -1;
        if (c.save)
        {
            for (int i = 0; i < kFavSlots && slot < 0; ++i)
                if (user_.slots[(size_t)i].used() && !strcasecmp(user_.slots[(size_t)i].name.c_str(), c.name.c_str())) slot = i;
            for (int i = 0; i < kFavSlots && slot < 0; ++i)
                if (!user_.slots[(size_t)i].used()) slot = i;
            if (slot >= 0) user_.slots[(size_t)slot] = {c.name, c.state};
        }
        else if (user_.slots[(size_t)c.slot].name == c.name) // still the preset that was picked
            user_.slots[(size_t)c.slot] = UserPreset();
        user_.save();
        stamp_ = user_.stamp();
        std::lock_guard<std::mutex> g(mutex_);
        names_ = user_.slots; // (what we meant to write, also when the drive refused)
        nameProgramsLocked();
        if (c.save && slot >= 0) currentProgram_ = kFactory + slot; // the new preset is the picked one
        display_ = true;
    }

    void reloadPresets()
    {
        std::lock_guard<std::mutex> file(UserPresets::lock());
        reloadLocked();
    }

    void reloadLocked() // UserPresets::lock() held
    {
        user_.load();
        stamp_ = user_.stamp();
        std::lock_guard<std::mutex> g(mutex_);
        names_ = user_.slots;
        nameProgramsLocked();
    }

    void nameProgramsLocked()
    {
        for (int i = 0; i < kFavSlots; ++i)
        {
            char number[16];
            std::snprintf(number, sizeof number, "U%02d ", i + 1);
            programs_[(size_t)(kFactory + i)].name = number + (names_[(size_t)i].used() ? names_[(size_t)i].name : std::string("--"));
        }
    }

    std::string currentName() // mutex_ held
    {
        const int p = currentProgram();
        if (p >= 0 && p < kFactory) return kFactoryPresets[p].name;
        if (p >= kFactory && p < kFactory + kFavSlots) return names_[(size_t)(p - kFactory)].name;
        return "";
    }

    // The sound as it is, as a preset holds it: "key=value;..." in units and labels.
    std::string presetState() const
    {
        char buf[kStateKeys];
        int n = 0;
        for (int i = 0; i < NPARAMS && n < kStateKeys - 64; ++i)
        {
            if (!(kPresetParams >> i & 1)) continue;
            const param_t& p = PARAMS[i];
            if (p.nopts)
                n += std::snprintf(buf + n, sizeof buf - (size_t)n, "%s=%s;", p.key,
                                   p.opts[std::min(std::max((int)std::lround(get(i)), 0), p.nopts - 1)]);
            else
                n += std::snprintf(buf + n, sizeof buf - (size_t)n, "%s=%g;", p.key, (double)get(i));
        }
        return std::string(buf, (size_t)n);
    }

    // Every preset parameter takes the preset's value, or its default where the preset has none.
    void applyPreset(const std::string& state)
    {
        float value[NPARAMS];
        for (int i = 0; i < NPARAMS; ++i) value[i] = param(i).def;
        forFields(state.c_str(), state.c_str() + state.size(), [&](int i, float plain) { value[i] = plain; });
        uint64_t bits = 0;
        for (int i = 0; i < NPARAMS; ++i)
            if (kPresetParams >> i & 1)
            {
                set(i, value[i]);
                bits |= 1ull << i;
            }
        notify_.fetch_or(bits);
    }

    // "key=value;..." between s and end: f(parameter, plain value) for each field that parses.
    template <class F> static void forFields(const char* s, const char* end, F f)
    {
        while (s < end)
        {
            const char* semi = static_cast<const char*>(std::memchr(s, ';', (size_t)(end - s)));
            if (!semi) break;
            const char* eq = static_cast<const char*>(std::memchr(s, '=', (size_t)(semi - s)));
            if (!eq) break;
            char key[64], value[64];
            float plain = 0;
            if (copyField(key, s, eq) && copyField(value, eq + 1, semi))
            {
                const int i = parseField(key, value, plain);
                if (i >= 0) f(i, plain);
            }
            s = semi + 1;
        }
    }

    static uint64_t allBits() { return NPARAMS == 64 ? ~0ull : (1ull << NPARAMS) - 1; }

    // Where a switch lands, in positions: a value on a position is a button, a preset or automation; between positions it
    // is a Q-Link, wheel or drag move, rounded the way it is moving (one tick = one position).
    static float settle(float pos, float cur, float last)
    {
        if (std::fabs(pos - std::round(pos)) <= 0.001f) return std::round(pos);
        const float dir = (last >= 0 && std::fabs(pos - last) < 0.5f) ? pos - last : pos - cur;
        if (dir == 0) return std::round(cur);
        return dir > 0 ? std::ceil(pos - 0.001f) : std::floor(pos + 0.001f);
    }

    void applyPending()
    {
        const uint64_t bits = pending_.exchange(0, std::memory_order_acquire);
        if (!bits) return;
        for (int i = 0; i < NPARAMS; ++i)
            if (bits >> i & 1) toEngine(i);
    }

    // The MF-104M's controller numbers (14-bit pairs: MSB first, LSB refines it).
    void handleMidi(const mpc::MidiEvent& e)
    {
        if (e.size < 3 || e.status() != 0xB0) return;
        const int cc = e.data[1] & 127, v = e.data[2] & 127;
        static const int kMsb[] = {7, 12, 13, 14, 15, 16};
        static const int kTarget[] = {P_OUTPUT, P_TIME, P_FEEDBACK, P_MIX, P_LFO_RATE, P_LFO_AMOUNT};
        for (int k = 0; k < 6; ++k)
        {
            if (cc == kMsb[k]) { msb_[k] = v; fromController(kTarget[k], v / 127.0f); return; }
            if (cc == kMsb[k] + 32) { fromController(kTarget[k], (msb_[k] * 128 + v) / 16383.0f); return; }
        }
        if (cc == 102) fromController(P_LFO_WAVE, (float)std::min(v / 16, 6) / 6.0f);
        else if (cc == 86) fromController(P_RANGE, v >= 64 ? 0.0f : 1.0f); // "0 = Slow, 64 = Fast"
        else if (cc == 80) fromController(P_EFFECT, v >= 64 ? 1.0f : 0.0f);
    }

    void fromController(int index, float norm)
    {
        setNormalised(index, norm);
        report_ |= 1ull << index;
    }

    // The host hears of controller changes from the audio thread, at most every kReportFrames.
    void reportControllers(int frames)
    {
        if ((reportWait_ -= frames) > 0) return;
        reportWait_ = 0;
        if (!report_) return;
        const uint64_t bits = report_;
        report_ = 0;
        reportWait_ = kReportFrames;
        for (int i = 0; i < NPARAMS; ++i)
            if (bits >> i & 1) notifyHostParameterChanged(i);
    }

    static bool copyField(char (&dst)[64], const char* from, const char* to)
    {
        const size_t n = (size_t)(to - from);
        if (n >= sizeof dst) return false;
        std::memcpy(dst, from, n);
        dst[n] = '\0';
        return true;
    }

    static int keyIndex(const char* key)
    {
        for (int i = 0; i < NPARAMS; ++i)
            if (!std::strcmp(PARAMS[i].key, key)) return i;
        return -1;
    }

    // The parameter a field names and its plain value, or -1.
    static int parseField(const char* key, const char* value, float& plain)
    {
        const int i = keyIndex(key);
        if (i < 0) return -1;
        const param_t& p = PARAMS[i];
        if (p.nopts)
        {
            for (int o = 0; o < p.nopts; ++o)
                if (!strcasecmp(value, p.opts[o])) { plain = (float)o; return i; }
            return -1;
        }
        char* rest = nullptr;
        const float v = std::strtof(value, &rest);
        if (rest == value || !std::isfinite(v)) return -1;
        plain = std::min(std::max(v, p.min), p.max);
        return i;
    }

    bbd::Engine* engine_ = nullptr;
    double rate_ = 0;
    std::vector<float> spare_;
    std::atomic<uint64_t> pending_{0}; // parameters the circuit has not taken yet
    std::atomic<int> position_[NPARAMS] = {};  // a switch's position, and
    std::atomic<float> lastPos_[NPARAMS] = {}; // where the host last put it (settle())
    std::atomic<bool> tapPending_{false};
    std::atomic<uint32_t> tapCancel_{0};
    std::atomic<double> tapTime_{0}, tapRate_{0}, delayMs_{0}; // for the readouts
    // audio thread only
    int msb_[6] = {};
    uint64_t report_ = 0;
    int reportWait_ = 0;
    // presets
    UserPresets user_;                // UserPresets::lock()
    unsigned long long stamp_ = 0;    // UserPresets::lock(): the file as last read
    std::mutex mutex_;                // the names, the program names, the keyboard's text, the queued changes
    std::mutex tickMutex_;            // one worker pass at a time
    std::vector<UserPreset> names_;   // mutex_
    std::vector<Change> changes_;     // mutex_
    std::string kbName_, kbState_;    // mutex_: the name being typed, the sound SAVE took
    bool shift_ = false;              // mutex_
    long long lastFire_[kLocals] = {};  // mutex_
    std::atomic<bool> held_[kLocals] = {}, release_[kLocals] = {};
    std::atomic<bool> kbOpen_{false}, kbDirty_{false}, loading_{false}, quit_{false};
    std::atomic<long long> ignoreUntil_{0};
    std::atomic<uint64_t> notify_{0}; // parameters a preset set, to tell the host
    std::thread worker_;
    bool display_ = false;            // worker
    long long lastDisplay_ = 0;       // worker
    long long readoutSig_ = -1;       // worker
    int counter_ = 0, ticks_ = 0;     // worker
#ifdef BB_PROFILE
    std::atomic<long long> profCalls_{0}, profFrames_{0}, profNs_{0}, profMax_{0}, profOver_{0};
    std::atomic<double> profRate_{0};
    long long profAt_ = 0;            // worker
#endif
};

// The entry is MPC_PLUGIN_ENTRY's, with some calls taken first: effSetChunk (marks a state load), effSetProgram (loads
// the preset), and the program names (the worker renames them).
namespace {
VstIntPtr bbdDispatcher(AEffect* e, VstInt32 opcode, VstInt32 index, VstIntPtr value, void* ptr, float opt)
{
    Bbd104Plugin* p = static_cast<Bbd104Plugin*>(e->object);
    if (p && opcode == effSetChunk && ptr && value > 0)
    {
        p->stateLoading(true);
        const VstIntPtr r = mpc::detail::dispatcher(e, opcode, index, value, ptr, opt);
        p->stateLoading(false);
        return r;
    }
    if (p && opcode == effSetProgram)
    {
        int before;
        {
            std::lock_guard<std::mutex> g(p->namesMutex());
            before = p->currentProgram();
            mpc::detail::dispatcher(e, opcode, index, value, ptr, opt);
        }
        p->programPicked((int)value, before);
        return 0;
    }
    if (p && (opcode == effGetProgram || opcode == effGetProgramName || opcode == effGetProgramNameIndexed))
    {
        std::lock_guard<std::mutex> g(p->namesMutex());
        return mpc::detail::dispatcher(e, opcode, index, value, ptr, opt);
    }
    return mpc::detail::dispatcher(e, opcode, index, value, ptr, opt);
}
} // namespace

#ifdef BB_TEST
#define BB_PLUGIN(e) static_cast<Bbd104Plugin*>((e)->object)
extern "C" MPC_EXPORT double bb_dbg_clock(AEffect* e) { return BB_PLUGIN(e)->dbgEngine().clockHz(); }
extern "C" MPC_EXPORT double bb_dbg_delay(AEffect* e) { return BB_PLUGIN(e)->dbgEngine().delaySeconds(); }
extern "C" MPC_EXPORT float bb_dbg_control(AEffect* e, int which)
{
    const bbd::Controls& c = BB_PLUGIN(e)->dbgEngine().c;
    const float v[] = {c.time, c.feedback, (float)c.range, c.drive, c.output, c.mix, (float)c.wave, c.lfoRate, c.lfoAmount,
                       (float)c.effect, (float)c.spillover, (float)c.timeSync, (float)c.timeDiv, (float)c.lfoSync, (float)c.lfoDiv, 0, (float)c.outMode};
    return which >= 0 && which < (int)(sizeof v / sizeof v[0]) ? v[which] : -1;
}
extern "C" MPC_EXPORT void bb_dbg_tick(AEffect* e) { BB_PLUGIN(e)->tick(true); }
extern "C" MPC_EXPORT void bb_dbg_no_guards(AEffect* e) { BB_PLUGIN(e)->dbgNoGuards(); }
extern "C" MPC_EXPORT int bb_dbg_presets(AEffect* e) { return BB_PLUGIN(e)->dbgUserPresets(); }
#endif

extern "C" MPC_EXPORT AEffect* VSTPluginMain(audioMasterCallback host)
{
    if (host != nullptr && host(nullptr, audioMasterVersion, 0, 0, nullptr, 0.0f) == 0) return nullptr; // host is VST1 only
    Bbd104Plugin* plugin = new Bbd104Plugin();
    AEffect* e = mpc::detail::createEffect(plugin, host);
    if (e)
    {
        e->dispatcher = bbdDispatcher;
#ifndef BB_TEST
        plugin->startWorker();
#endif
    }
    return e;
}
