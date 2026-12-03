// LPF-101: the native MPC front end (common/src/pedal_plugin.h) around the circuit model (engine.h).
// The MF-101 has no MIDI; its expression-pedal inputs are the MPC's automation and Q-Links here. A preset holds the sound:
// not the OUTPUT trim, the EFFECT switch or the CHANNELS setting.
#define USER_PRESETS_MAGIC "L101PRESETS 1"
#include "params.h"
#include "presets.h"

#include "pedal_plugin.h"

#include "engine.h"

#define BB_FOURCC(...) MPC_FOURCC(__VA_ARGS__) // (expands BB_UID first)
#ifndef BB_NAME
#define BB_NAME "LPF-101 Lowpass Filter"
#endif
#ifndef BB_UID
#define BB_UID 'L', '1', '0', '1' // released identity: never change. The beta build passes its own (build.sh).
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

class Lpf101Plugin : public pedal::PluginBase
{
public:
    Lpf101Plugin() : PluginBase(makeInfo(), "lpf101")
    {
        engine_ = new lpf::Engine();
        init();
    }
    ~Lpf101Plugin() override
    {
        stopWorker();
        delete engine_;
    }

#ifdef BB_TEST
    const lpf::Engine& dbgEngine() const { return *engine_; }
#endif

protected:
    void toEngine(int i, float v) override
    {
        lpf::Controls& c = engine_->c;
        const int k = (int)std::lround(v);
        switch (i)
        {
        case P_CUTOFF: c.cutoff = v; break;
        case P_RESONANCE: c.resonance = v; break;
        case P_AMOUNT: c.amount = v; break;
        case P_MIX: c.mix = v; break;
        case P_DRIVE: c.drive = v; break;
        case P_SMOOTH: c.smooth = k; break;
        case P_POLES: c.poles = k; break;
        case P_EFFECT: c.effect = k; break;
        case P_OUTPUT: c.output = v; break;
        case P_CHANNELS: c.mono = k; break;
        default: break;
        }
    }
    void enginePrepare(double sampleRate) override { engine_->prepare(sampleRate); }
    void engineSettle() override { engine_->settle(); }
    void engineProcess(const float* inL, const float* inR, float* outL, float* outR, int n, const pedal::HostTime&) override
    {
        engine_->process(inL, inR, outL, outR, n);
    }

    bool readout(int index, float plain, std::string& out) override
    {
        char b[32];
        if (index == P_CUTOFF)
        {
            const double hz = lpf::cutoffHz(plain);
            std::snprintf(b, sizeof b, hz < 1000 ? "%.0f Hz" : hz < 10000 ? "%.2f kHz" : "%.1f kHz", hz < 1000 ? hz : hz / 1000);
            out = b;
            return true;
        }
        if (index == P_OUTPUT)
        {
            std::snprintf(b, sizeof b, "%+.1f dB", plain);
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

private:
    lpf::Engine* engine_ = nullptr;
};

PEDAL_PLUGIN_ENTRY(Lpf101Plugin)

#ifdef BB_TEST
// the circuit's value of parameter i (host_test.cpp)
extern "C" MPC_EXPORT float lpf_dbg_control(AEffect* e, int i)
{
    const lpf::Controls& c = static_cast<Lpf101Plugin*>(static_cast<mpc::Plugin*>(e->object))->dbgEngine().c;
    const float v[] = {c.cutoff, c.resonance, c.amount, c.mix, c.drive, (float)c.smooth, (float)c.poles, (float)c.effect, c.output, (float)c.mono};
    static_assert(sizeof v / sizeof v[0] == NPARAMS, "one value per circuit parameter");
    return i >= 0 && i < NPARAMS ? v[i] : -1;
}
#endif
