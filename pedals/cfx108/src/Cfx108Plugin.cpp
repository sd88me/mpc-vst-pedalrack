// CFX-108: the native MPC front end (common/src/pedal_plugin.h) around the circuit model (engine.h). As the MF-108M: TAP
// TEMPO sets the LFO (three taps), turning LFO RATE gives it back to the knob; MIDI notes set the delay time (a tuned comb)
// until TIME moves; the LFO follows the MPC's tempo when SYNC is on. A preset holds the sound: not OUTPUT, the EFFECT
// switch, SYNC and its division, R OUT or MIDI NOTES.
#define USER_PRESETS_MAGIC "C108PRESETS 1"
#include "params.h"
#include "presets.h"

#include "pedal_plugin.h"

#include "engine.h"

#define BB_FOURCC(...) MPC_FOURCC(__VA_ARGS__) // (expands BB_UID first)
#ifndef BB_NAME
#define BB_NAME "CFX-108 Chorus Flanger"
#endif
#ifndef BB_UID
#define BB_UID 'C', '1', '0', '8' // released identity: never change. The beta build passes its own (build.sh).
#endif

namespace {

mpc::PluginInfo makeInfo()
{
    mpc::PluginInfo i;
    i.name = BB_NAME;
    i.vendor = "sd88me";
    i.uniqueId = BB_FOURCC(BB_UID);
    i.version = 1000; // 1.0.0
    i.isInstrument = false;
    i.wantsMidi = true; // notes set the delay time
    i.numInputs = 2;
    i.numOutputs = 2;
    return i;
}

} // namespace

class Cfx108Plugin : public pedal::PluginBase
{
public:
    Cfx108Plugin() : PluginBase(makeInfo(), "cfx108")
    {
        engine_ = new cfx::Engine();
        init();
    }
    ~Cfx108Plugin() override
    {
        stopWorker();
        delete engine_;
    }

#ifdef BB_TEST
    const cfx::Engine& dbgEngine() const { return *engine_; }
#endif

protected:
    void toEngine(int i, float v) override
    {
        cfx::Controls& c = engine_->c;
        const int k = (int)std::lround(v);
        switch (i)
        {
        case P_TIME: if (v != c.time) engine_->cancelNote(); c.time = v; break; // TIME takes the delay back from a MIDI note
        case P_FEEDBACK: c.feedback = v; break;
        case P_MIX: c.mix = v; break;
        case P_RATE: c.rate = v; break;
        case P_AMOUNT: c.amount = v; break;
        case P_WAVE: c.wave = k; break;
        case P_RANGE: if (k != c.range) engine_->cancelNote(); c.range = k; break;
        case P_DRIVE: c.drive = v; break;
        case P_OUTPUT: c.output = v; break;
        case P_EFFECT: c.effect = k; break;
        case P_SYNC: c.sync = k; break;
        case P_DIV: c.div = k; break;
        case P_ROUT: c.rout = k; break;
        case P_MULT: c.mult = k; break;
        case P_NOTES: c.notes = k; break;
        default: break;
        }
    }
    void enginePrepare(double sampleRate) override { engine_->prepare(sampleRate); }
    void engineSettle() override { engine_->settle(); }
    void engineProcess(const float* inL, const float* inR, float* outL, float* outR, int n, const pedal::HostTime& ht) override
    {
        if (tapCancel_.exchange(false)) engine_->cancelTap();
        engine_->process(inL, inR, outL, outR, n, ht);
        tapped_.store(engine_->tappedRate());
        delayMs_.store(1000 * engine_->delaySeconds());
    }
    void onTap() override { engine_->tap(); }
    void onParam(int index) override
    {
        if (index == P_RATE) tapCancel_.store(true); // the knob takes the LFO back (TIME takes the delay back: toEngine)
    }
    void onMidi(const mpc::MidiEvent& e) override
    {
        if (e.size >= 3 && (e.data[0] & 0xF0) == 0x90 && e.data[2] > 0) engine_->note(e.data[1]);
    }

    bool readout(int index, float plain, std::string& out) override
    {
        char b[48];
        if (index == P_RATE)
        {
            if (std::lround(get(P_SYNC)) == 1)
                std::snprintf(b, sizeof b, "SYNC %s", pedal::kDivNames[pedal::clamp((int)std::lround(get(P_DIV)), 0, pedal::kDivs - 1)]);
            else if (tapped_.load() > 0)
                std::snprintf(b, sizeof b, "TAP %.2f Hz", tapped_.load());
            else
            {
                const double hz = cfx::lfoHz(plain);
                std::snprintf(b, sizeof b, hz < 1 ? "%.2f Hz" : "%.1f Hz", hz);
            }
            out = b;
            return true;
        }
        if (index == P_TIME)
        {
            std::snprintf(b, sizeof b, "%.1f ms", delayMs_.load());
            out = b;
            return true;
        }
        if (index == P_FEEDBACK)
        {
            const double g = cfx::loopGain(plain);
            std::snprintf(b, sizeof b, std::fabs(g) < 0.005 ? "0" : "%+.0f%%", 100 * g);
            out = b;
            return true;
        }
        if (index == P_DRIVE)
        {
            std::snprintf(b, sizeof b, "%+.1f dB", 20 * std::log10(cfx::driveGain(plain)));
            out = b;
            return true;
        }
        if (index == P_OUTPUT)
        {
            const double g = cfx::outputGain(plain);
            if (g < 1e-4) std::snprintf(b, sizeof b, "-inf dB");
            else std::snprintf(b, sizeof b, "%+.1f dB", 20 * std::log10(g));
            out = b;
            return true;
        }
        if (index < NPARAMS && !PARAMS[index].nopts)
        {
            std::snprintf(b, sizeof b, "%.1f", plain);
            out = b;
            return true;
        }
        return false;
    }
    // RATE's text depends on SYNC, the division and TAP; TIME's on the range, the LFO's depth, a note and the multiplier
    long long readoutSig() override
    {
        return std::lround(get(P_SYNC)) | std::lround(get(P_DIV)) << 1 |
               (long long)(tapped_.load() > 0 ? std::lround(tapped_.load() * 100) + 1 : 0) << 6 |
               (long long)std::lround(delayMs_.load() * 10) << 24;
    }

private:
    cfx::Engine* engine_ = nullptr;
    std::atomic<bool> tapCancel_{false};
    std::atomic<double> tapped_{0}, delayMs_{0};
};

PEDAL_PLUGIN_ENTRY(Cfx108Plugin)

#ifdef BB_TEST
// the circuit's value of parameter i (host_test.cpp)
extern "C" MPC_EXPORT float cfx_dbg_control(AEffect* e, int i)
{
    const cfx::Controls& c = static_cast<Cfx108Plugin*>(static_cast<mpc::Plugin*>(e->object))->dbgEngine().c;
    const float v[] = {c.time, c.feedback, c.mix, c.rate, c.amount, (float)c.wave, (float)c.range, c.drive, c.output,
                       (float)c.effect, (float)c.sync, (float)c.div, (float)c.rout, (float)c.mult, (float)c.notes};
    static_assert(sizeof v / sizeof v[0] == NPARAMS, "one value per circuit parameter");
    return i >= 0 && i < NPARAMS ? v[i] : -1;
}
extern "C" MPC_EXPORT double cfx_dbg_delay(AEffect* e) { return static_cast<Cfx108Plugin*>(static_cast<mpc::Plugin*>(e->object))->dbgEngine().delaySeconds(); }
#endif
