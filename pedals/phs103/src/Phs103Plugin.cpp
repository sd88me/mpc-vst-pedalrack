// PHS-103: the native MPC front end (common/src/pedal_plugin.h) around the circuit model (engine.h).
// The MF-103 has no MIDI; its expression-pedal inputs are the MPC's automation and Q-Links here. A preset holds the sound
// (OUTPUTS too: AUDIO | AUX is the rotating speaker): not OUTPUT LEVEL or the EFFECT switch.
#define USER_PRESETS_MAGIC "P103PRESETS 1"
#include "params.h"
#include "presets.h"

#include "pedal_plugin.h"

#include "engine.h"

#define BB_FOURCC(...) MPC_FOURCC(__VA_ARGS__) // (expands BB_UID first)
#ifndef BB_NAME
#define BB_NAME "PHS-103 Phaser"
#endif
#ifndef BB_UID
#define BB_UID 'P', '1', '0', '3' // released identity: never change. The beta build passes its own (build.sh).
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
    i.wantsMidi = false;
    i.numInputs = 2;
    i.numOutputs = 2;
    return i;
}

} // namespace

class Phs103Plugin : public pedal::PluginBase
{
public:
    Phs103Plugin() : PluginBase(makeInfo(), "phs103")
    {
        engine_ = new phs::Engine();
        init();
    }
    ~Phs103Plugin() override
    {
        stopWorker();
        delete engine_;
    }

#ifdef BB_TEST
    const phs::Engine& dbgEngine() const { return *engine_; }
#endif

protected:
    void toEngine(int i, float v) override
    {
        phs::Controls& c = engine_->c;
        const int k = (int)std::lround(v);
        switch (i)
        {
        case P_RATE: c.rate = v; break;
        case P_AMOUNT: c.amount = v; break;
        case P_SWEEP: c.sweep = v; break;
        case P_RESONANCE: c.resonance = v; break;
        case P_DRIVE: c.drive = v; break;
        case P_OUTPUT: c.output = v; break;
        case P_LFO_RANGE: c.hi = k; break;
        case P_STAGES: c.twelve = k; break;
        case P_EFFECT: c.effect = k; break;
        case P_OUTPUTS: c.outputs = k; break;
        case P_LFO_SYNC: c.lfoSync = k; break;
        case P_LFO_DIV: c.lfoDiv = k; break;
        default: break;
        }
    }
    void enginePrepare(double sampleRate) override { engine_->prepare(sampleRate); }
    void engineSettle() override { engine_->settle(); }
    void engineProcess(const float* inL, const float* inR, float* outL, float* outR, int n, const pedal::HostTime& ht) override
    {
        engine_->process(inL, inR, outL, outR, n, ht);
    }

    bool readout(int index, float plain, std::string& out) override
    {
        char b[32];
        if (index == P_RATE)
        {
            if (std::lround(get(P_LFO_SYNC)) == 1)
                std::snprintf(b, sizeof b, "SYNC %s", pedal::kDivNames[pedal::clamp((int)std::lround(get(P_LFO_DIV)), 0, pedal::kDivs - 1)]);
            else
            {
                const double hz = phs::rateHz(plain, (int)std::lround(get(P_LFO_RANGE)));
                std::snprintf(b, sizeof b, hz < 0.1 ? "%.3f Hz" : hz < 1 ? "%.2f Hz" : hz < 10 ? "%.1f Hz" : "%.0f Hz", hz);
            }
            out = b;
            return true;
        }
        if (index == P_SWEEP)
        {
            const double hz = phs::sweepHz(plain);
            std::snprintf(b, sizeof b, hz < 1000 ? "%.0f Hz" : "%.2f kHz", hz < 1000 ? hz : hz / 1000);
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
    // RATE's text depends on LO / HI and SYNC
    long long readoutSig() override
    {
        return std::lround(get(P_LFO_RANGE)) | std::lround(get(P_LFO_SYNC)) << 1 | std::lround(get(P_LFO_DIV)) << 2;
    }

private:
    phs::Engine* engine_ = nullptr;
};

PEDAL_PLUGIN_ENTRY(Phs103Plugin)

#ifdef BB_TEST
// the circuit's value of parameter i (host_test.cpp)
extern "C" MPC_EXPORT float phs_dbg_control(AEffect* e, int i)
{
    const phs::Controls& c = static_cast<Phs103Plugin*>(static_cast<mpc::Plugin*>(e->object))->dbgEngine().c;
    const float v[] = {c.rate, c.amount, c.sweep, c.resonance, c.drive, c.output, (float)c.hi, (float)c.twelve, (float)c.effect,
                       (float)c.outputs, (float)c.lfoSync, (float)c.lfoDiv};
    static_assert(sizeof v / sizeof v[0] == NPARAMS, "one value per circuit parameter");
    return i >= 0 && i < NPARAMS ? v[i] : -1;
}
#endif
