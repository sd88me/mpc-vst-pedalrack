// The series' native MPC front end (MPC Plugin SDK framework, mpc::Plugin), BBD-104's (pedals/bbd104/src/Bbd104Plugin.cpp)
// made generic: a pedal derives from pedal::PluginBase, owns its circuit and fills in the hooks below; this file does the
// parameters, the presets and the threads. Include the pedal's generated params.h and presets.h first.
//
// Threads: the circuit belongs to the audio thread. parameterChanged() (any thread) only settles the value and sets a
// pending bit; process() hands pending values to the circuit at the start of the block. The audio thread takes no lock.
// A worker thread does what the presets need: the preset file, releasing the momentary buttons, telling the host.
//
// Presets: the PRESET menu (VST programs) lists the factory presets (vst/presets.json; also shipped as MPC preset files in the
// plugin folder's Presets/), then kFavSlots user presets ("U01 <name>"): the user's MPC preset files (xpl_presets.h), which the
// MPC's own save icon writes too. SAVE opens the drawn keyboard (kb_open = 1) with the picked preset's name, and its SAVE key
// writes the sound as it was when the keyboard opened as <name>.xpl (over a file of that name). DELETE removes the picked user
// preset's file. The buttons and keys are parameters after the circuit's (local_params.py).
#pragma once

#include "mpc_plugin.h"

#include "pedal_dsp.h"
#include "xpl_presets.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <mutex>
#include <string>
#include <strings.h>
#include <thread>
#include <vector>
#ifdef BB_PROFILE
#include <ctime>
#include <unistd.h>
#endif

static_assert(NPARAMS <= 64, "one pending bit per circuit parameter");

namespace pedal {

constexpr long long kRepeatMs = 250;    // a button's second report of one tap
constexpr long long kTapRepeatMs = 150; // TAP TEMPO: taps up to 400 BPM
constexpr long long kRepickMs = 2000;   // the host picking the saved program again after a state load
constexpr int kStateKeys = 1024;        // a preset's text at most
constexpr int kReportFrames = 1024;     // MIDI controller changes reach the screen at most this often
constexpr int kLocals = NTOTAL - NPARAMS;

inline long long nowMs()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

class PluginBase : public mpc::Plugin
{
public:
    // slug: names the old user presets file (<slug>-presets.dat, moved to preset files once) and the profile log.
    PluginBase(const mpc::PluginInfo& info, const char* slug) : mpc::Plugin(info), slug_(slug)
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
    }

    ~PluginBase() override { stopWorker(); }

    // The derived constructor's last step (the hooks are virtual): the presets file, then every value to the circuit.
    void init()
    {
        // (Not mpc::contentPath(): a function-local static std::string segfaults at dlclose.)
        const std::string folder = mpc::detail::computePluginFolder();
        user_.open(folder, slug_);
        user_.retarget(mpc::detail::libraryPath());
        moveOldPresets();
        reloadPresets();
        for (int i = 0; i < NPARAMS; ++i) toEngine(i, get(i));
        enginePrepare(48000);
        pending_.store(allBits());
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
    // The derived destructor's first step (the worker calls the hooks).
    void stopWorker()
    {
        quit_.store(true);
        if (worker_.joinable()) worker_.join();
    }

    void prepare(double sampleRate, int) override
    {
        if (sampleRate > 1000 && sampleRate != rate_)
        {
            rate_ = sampleRate;
            applyPending();
            enginePrepare(sampleRate);
        }
    }

    // On resume and after a state load: the controls jump to their values rather than gliding there.
    void reset() override
    {
        applyPending();
        engineSettle();
    }

    // ---- audio ---------------------------------------------------------------------------------------------------------
    void process(mpc::ProcessContext& ctx) override
    {
#ifdef BB_PROFILE // ./build.sh <pedal> profile: how long each call takes, logged to /tmp/<slug>-profile.txt (tick())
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
        applyPending(); // the knobs first, then the block's MIDI (a note in the same block as a knob move wins)
        for (int i = 0; i < ctx.numMidiEvents; ++i) onMidi(ctx.midi[i]);
        if (tapPending_.exchange(false)) onTap();
        HostTime ht;
        ht.valid = ctx.transport.valid && ctx.transport.tempoValid;
        ht.playing = ctx.transport.playing;
        ht.bpm = ctx.transport.bpm;
        ht.ppq = ctx.transport.ppqValid ? ctx.transport.ppqPos : 0.0;
        // in place: the circuit reads each input sample before it writes that output sample (the host's buffers may alias)
        float* r = outR ? outR : scratch(n);
        if (!inL)
        {
            std::memset(outL, 0, sizeof(float) * (size_t)n);
            std::memset(r, 0, sizeof(float) * (size_t)n);
            engineProcess(outL, r, outL, r, n, ht);
        }
        else
            engineProcess(inL, inR, outL, r, n, ht);
        reportControllers(n);
    }

    // ---- parameters ----------------------------------------------------------------------------------------------------
    void parameterChanged(int index, float plain) override
    {
        (void)plain;
        if (index == kFavName) // display only (the typed name's counter): a saved state restores it, anything else the host writes does not stay
        {
            if (loading_.load())
            {
                const float n = getNormalised(index);
                std::lock_guard<std::mutex> g(mutex_);
                nameNorm_.store(n);
                counter_ = (int)std::lround(n * 1023.0f);
                shownName_ = kbName_;
            }
            else
                values_[(size_t)index]->store(nameNorm_.load(), std::memory_order_relaxed);
            return;
        }
        if (index == kKbOpen) // the plugin's own (SAVE opens the keyboard, CANCEL / SAVE close it): a saved state restores it as it was,
        {                     // anything else the host writes does not stay
            if (loading_.load())
            {
                const bool open = getNormalised(index) >= 0.5f;
                std::lock_guard<std::mutex> g(mutex_);
                if (open && !kbOpen_.load())
                {
                    kbState_ = presetState();
                    kbName_ = UserPresets::clean(currentName());
                    shift_ = false;
                }
                kbOpen_.store(open);
                kbDirty_.store(true);
            }
            else
                values_[(size_t)index]->store(kbOpen_.load() ? 1.0f : 0.0f, std::memory_order_relaxed);
            return;
        }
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
        onParam(index);
        pending_.fetch_or(1ull << index, std::memory_order_release);
    }

    bool formatValue(int index, float plain, std::string& out) override
    {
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
        if (index >= 0 && index < NPARAMS) return readout(index, plain, out);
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
            // (a project saved with the keyboard open cannot open it: the host's writes to kb_open do not stay)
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
            std::lock_guard<std::mutex> file(XplPresets::lock());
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
            notifyHostParameterChanged(kFavName); // its value moved with the text (nameMoved), in the same call as the key
            display_ = true;
        }
        const long long sig = readoutSig(); // readouts that depend on other parameters or on the circuit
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
                if (FILE* f = std::fopen(("/tmp/" + slug_ + "-profile.txt").c_str(), "a"))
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

#ifdef BB_TEST // offline test hooks; absent from the plugin builds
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
        for (const XplPresets::Slot& p : names_) n += p.used() ? 1 : 0;
        return n;
    }
#endif

protected:
    // ---- the pedal's hooks ---------------------------------------------------------------------------------------------
    virtual void toEngine(int index, float value) = 0;  // audio thread (and init): a circuit parameter's settled value
    virtual void enginePrepare(double sampleRate) = 0;  // audio thread
    virtual void engineSettle() = 0;                    // audio thread: the controls jump to their values
    virtual void engineProcess(const float* inL, const float* inR, float* outL, float* outR, int n, const HostTime& ht) = 0;
    virtual void onTap() {}                             // audio thread: TAP was pressed
    virtual void onParam(int) {}                        // parameter thread: a circuit parameter moved (before the circuit has it)
    virtual void onMidi(const mpc::MidiEvent&) {}       // audio thread
    virtual bool readout(int, float, std::string&) { return false; } // a value's text; false: the host's own
    virtual long long readoutSig() { return 0; }        // worker: changes when a readout's text changes for another reason

    // A MIDI controller moved a parameter (audio thread): the host hears of it at most every kReportFrames.
    void fromController(int index, float norm)
    {
        setNormalised(index, norm);
        report_ |= 1ull << index;
    }

private:
    struct Change { bool save; std::string name, state, path; }; // save: name + state; else delete the file at path

    float* scratch(int n)
    {
        if ((int)spare_.size() < n) spare_.resize((size_t)n); // (only a mono host; sized once)
        return spare_.data();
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
            nameMoved();
            kbDirty_.store(true);
        }
        else if (index == kFavDel)
        {
            const int slot = currentProgram() - kFactory;
            if (slot >= 0 && slot < kFavSlots && names_[(size_t)slot].used())
                changes_.push_back({false, names_[(size_t)slot].name, "", names_[(size_t)slot].path});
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
            changes_.push_back({true, name, kbState_, ""});
            kbOpen_.store(false);
        }
        nameMoved();
        kbDirty_.store(true);
    }

    // The typed name changed (mutex_ held): the Preset Name field's value moves at once (the host re-reads a text only when its value moves),
    // so a state saved after the key already holds it and nothing moves it later.
    void nameMoved()
    {
        values_[(size_t)kKbOpen]->store(kbOpen_.load() ? 1.0f : 0.0f, std::memory_order_relaxed); // the keyboard's state, at once too
        if (kbName_ == shownName_) return;
        shownName_ = kbName_;
        counter_ = (counter_ + 1) % 1024;
        const float n = param(kFavName).toNormalised((float)counter_);
        nameNorm_.store(n);
        values_[(size_t)kFavName]->store(n, std::memory_order_relaxed);
    }

    void change(const Change& c) // worker
    {
        std::lock_guard<std::mutex> file(XplPresets::lock());
        if (c.save) user_.write(c.name, xplText(c.name, c.state));
        else user_.remove(c.path);
        user_.load();
        stamp_ = user_.stamp();
        std::lock_guard<std::mutex> g(mutex_);
        names_ = user_.slots;
        nameProgramsLocked();
        if (c.save) // the new preset is the picked one
            for (int i = 0; i < kFavSlots; ++i)
                if (names_[(size_t)i].used() && !strcasecmp(names_[(size_t)i].name.c_str(), UserPresets::clean(XplPresets::fileName(c.name)).c_str()))
                    currentProgram_ = kFactory + i;
        display_ = true;
    }

    // The MPC preset file for a sound: the framework's state chunk (every parameter at its default, the preset's values over
    // it) in a VST bank, in the MPC's XML, naming this library's path and uid (the MPC loads it only then).
    std::string xplText(const std::string& name, const std::string& state)
    {
        std::vector<float> v((size_t)numParams());
        for (int i = 0; i < numParams(); ++i) v[(size_t)i] = param(i).def;
        forFields(state.c_str(), state.c_str() + state.size(), [&](int i, float plain) { v[(size_t)i] = plain; });
        std::vector<uint8_t> chunk, extra;
        auto putU32 = [&chunk](uint32_t x) { for (int k = 0; k < 4; ++k) chunk.push_back((uint8_t)(x >> (8 * k))); };
        auto putF32 = [&putU32](float f) { uint32_t x; std::memcpy(&x, &f, 4); putU32(x); };
        chunk.insert(chunk.end(), {'M', 'P', 'C', 'P'});
        putU32(2);
        putU32((uint32_t)numParams());
        for (int i = 0; i < numParams(); ++i)
        {
            const std::string& id = param(i).id;
            chunk.push_back((uint8_t)std::min<size_t>(id.size(), 255));
            chunk.insert(chunk.end(), id.begin(), id.begin() + (long)std::min<size_t>(id.size(), 255));
            putF32(v[(size_t)i]);
            putF32(param(i).toNormalised(v[(size_t)i]));
        }
        saveExtraState(extra);
        putU32((uint32_t)extra.size());
        chunk.insert(chunk.end(), extra.begin(), extra.end());
        std::vector<uint8_t> bank;
        auto be32 = [&bank](uint32_t x) { for (int k = 3; k >= 0; --k) bank.push_back((uint8_t)(x >> (8 * k))); };
        bank.insert(bank.end(), {'C', 'c', 'n', 'K'});
        be32((uint32_t)(160 + chunk.size() - 8));
        bank.insert(bank.end(), {'F', 'B', 'C', 'h'});
        be32(1);
        be32((uint32_t)info().uniqueId);
        be32((uint32_t)info().version);
        be32((uint32_t)programs_.size());
        bank.resize(156, 0);
        be32((uint32_t)chunk.size());
        bank.insert(bank.end(), chunk.begin(), chunk.end());
        char uid[16], when[32];
        std::snprintf(uid, sizeof uid, "%x", (unsigned)info().uniqueId);
        const std::time_t t = std::time(nullptr);
        std::strftime(when, sizeof when, "%Y-%m-%d-%H-%M", std::localtime(&t));
        using X = XplPresets;
        return std::string("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n\n<pluginstate>\n  <version file=\"1\" date=\"") + when + "\"/>\n" +
               "  <PLUGIN name=\"" + X::xmlText(info().name) + "\" format=\"VST\" category=\"" + X::xmlText(user_.manifest("category")) +
               "\" manufacturer=\"" + X::xmlText(info().vendor) + "\" version=\"" + X::xmlText(user_.manifest("version")) + "\" file=\"" +
               X::xmlText(mpc::detail::libraryPath()) + "\" uid=\"" + uid + "\" isInstrument=\"0\" fileTime=\"0\" infoUpdateTime=\"0\" numInputs=\"" +
               std::to_string(info().numInputs) + "\" numOutputs=\"" + std::to_string(info().numOutputs) + "\" isShell=\"0\"/>\n" +
               "  <preset>" + X::xmlText(XplPresets::fileName(name)) + "</preset>\n  <state64>" + X::toBase64(bank) + "</state64>\n</pluginstate>\n";
    }

    // Once: the old <slug>-presets.dat's slots become preset files, and the .dat is renamed .dat.moved.
    void moveOldPresets()
    {
        std::lock_guard<std::mutex> file(XplPresets::lock());
        if (!user_.hasOldFile() || user_.dir().empty()) return;
        UserPresets old;
        old.open(user_.oldFile());
        old.load();
        bool ok = true;
        for (const UserPreset& p : old.slots)
            if (p.used()) ok = user_.write(p.name, xplText(p.name, p.state)) && ok;
        if (ok) std::rename(user_.oldFile().c_str(), (user_.oldFile() + ".moved").c_str());
    }

    void reloadPresets()
    {
        std::lock_guard<std::mutex> file(XplPresets::lock());
        reloadLocked();
    }

    void reloadLocked() // XplPresets::lock() held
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
            if (bits >> i & 1) toEngine(i, get(i));
    }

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

    std::string slug_;
    double rate_ = 0;
    std::vector<float> spare_;
    std::atomic<uint64_t> pending_{0}; // parameters the circuit has not taken yet
    std::atomic<int> position_[NPARAMS] = {};  // a switch's position, and
    std::atomic<float> lastPos_[NPARAMS] = {}; // where the host last put it (settle())
    std::atomic<bool> tapPending_{false};
    // audio thread only
    uint64_t report_ = 0;
    int reportWait_ = 0;
    // presets
    XplPresets user_;                 // XplPresets::lock()
    unsigned long long stamp_ = 0;    // XplPresets::lock(): the folder as last read
    std::mutex mutex_;                // the names, the program names, the keyboard's text, the queued changes
    std::mutex tickMutex_;            // one worker pass at a time
    std::vector<XplPresets::Slot> names_; // mutex_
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
    int counter_ = 0, ticks_ = 0;     // counter_: mutex_ (nameMoved); ticks_: worker
    std::string shownName_;           // mutex_: the typed name the Preset Name field's value stands for
    std::atomic<float> nameNorm_{0};  // the Preset Name field's value (the counter), normalised
#ifdef BB_PROFILE
    std::atomic<long long> profCalls_{0}, profFrames_{0}, profNs_{0}, profMax_{0}, profOver_{0};
    std::atomic<double> profRate_{0};
    long long profAt_ = 0;            // worker
#endif
};

// The entry is MPC_PLUGIN_ENTRY's, with some calls taken first: effSetChunk (marks a state load), effSetProgram (loads
// the preset), and the program names (the worker renames them).
inline VstIntPtr dispatcher(AEffect* e, VstInt32 opcode, VstInt32 index, VstIntPtr value, void* ptr, float opt)
{
    PluginBase* p = static_cast<PluginBase*>(static_cast<mpc::Plugin*>(e->object));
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

} // namespace pedal

#ifdef BB_TEST
#define PEDAL_TEST_EXPORTS                                                                                                    \
    extern "C" MPC_EXPORT void pd_dbg_tick(AEffect* e) { static_cast<pedal::PluginBase*>(static_cast<mpc::Plugin*>(e->object))->tick(true); } \
    extern "C" MPC_EXPORT void pd_dbg_no_guards(AEffect* e) { static_cast<pedal::PluginBase*>(static_cast<mpc::Plugin*>(e->object))->dbgNoGuards(); } \
    extern "C" MPC_EXPORT int pd_dbg_presets(AEffect* e) { return static_cast<pedal::PluginBase*>(static_cast<mpc::Plugin*>(e->object))->dbgUserPresets(); }
#define PEDAL_START_WORKER(p)
#else
#define PEDAL_TEST_EXPORTS
#define PEDAL_START_WORKER(p) (p)->startWorker()
#endif

// The VST2 entry for a pedal class: VSTPluginMain, the wrapped dispatcher, the worker started once the host is wired.
#define PEDAL_PLUGIN_ENTRY(Class)                                                                                              \
    PEDAL_TEST_EXPORTS                                                                                                        \
    extern "C" MPC_EXPORT AEffect* VSTPluginMain(audioMasterCallback host)                                                    \
    {                                                                                                                         \
        if (host != nullptr && host(nullptr, audioMasterVersion, 0, 0, nullptr, 0.0f) == 0) return nullptr;                   \
        Class* plugin = new Class();                                                                                          \
        AEffect* e = mpc::detail::createEffect(plugin, host);                                                                 \
        if (e)                                                                                                                \
        {                                                                                                                     \
            e->dispatcher = pedal::dispatcher;                                                                                \
            PEDAL_START_WORKER(plugin);                                                                                       \
        }                                                                                                                     \
        return e;                                                                                                             \
    }
