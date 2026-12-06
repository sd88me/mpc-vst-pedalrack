// VCF-JUNO: the native MPC front end (common/src/pedal_plugin.h) around the Juno filter (engine.h).
// A preset holds the sound (the panel, MIX and INPUT): not the OUTPUT trim, the EFFECT switch, QUALITY or CHANNELS.
#define USER_PRESETS_MAGIC "VJ06PRESETS 1"
#include "params.h"
#include "presets.h"

#include "pedal_plugin.h"

#include "engine.h"

#define BB_FOURCC(...) MPC_FOURCC(__VA_ARGS__) // (expands BB_UID first)
#ifndef BB_NAME
#define BB_NAME "Filter VCF-JUNO"
#endif
#ifndef BB_UID
#define BB_UID 'V', 'J', '0', '6' // released identity: never change. The beta build passes its own (build.sh).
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

class VcfJunoPlugin : public pedal::PluginBase
{
public:
    VcfJunoPlugin() : PluginBase(makeInfo(), "vcfjuno")
    {
        engine_ = new vj::Engine();
        init();
    }
    ~VcfJunoPlugin() override
    {
        stopWorker();
        delete engine_;
    }

#ifdef BB_TEST
    const vj::Engine& dbgEngine() const { return *engine_; }
#endif

protected:
    void toEngine(int i, float v) override
    {
        vj::Controls& c = engine_->c;
        const int k = (int)std::lround(v);
        switch (i)
        {
        case P_CUTOFF: c.cutoff = v; break;
        case P_RESONANCE: c.resonance = v; break;
        case P_ENV_AMOUNT: c.envAmount = v; break;
        case P_LFO_RATE: c.lfoRate = v; break;
        case P_LFO_DEPTH: c.lfoDepth = v; break;
        case P_MODE: c.mode = k; break;
        case P_MODEL: c.model = k; break;
        case P_HPF: c.hpf = k; break;
        case P_MIX: c.mix = v; break;
        case P_EFFECT: c.effect = k; break;
        case P_INPUT: c.input = v; break;
        case P_OUTPUT: c.output = v; break;
        case P_QUALITY: c.quality = k; break;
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
        switch (index)
        {
        case P_INPUT:
        case P_OUTPUT: std::snprintf(b, sizeof b, "%+.1f dB", plain); break;
        case P_CUTOFF:
        {
            const double hz = vj::cutoffHz(plain);
            if (hz < 1000) std::snprintf(b, sizeof b, "%.0f Hz", hz);
            else std::snprintf(b, sizeof b, "%.2f kHz", hz / 1000);
            break;
        }
        case P_LFO_RATE: std::snprintf(b, sizeof b, "%.2f Hz", vj::lfoHz(plain)); break;
        case P_ENV_AMOUNT: std::snprintf(b, sizeof b, "%+.1f oct", vj::envOct(plain)); break;
        case P_LFO_DEPTH: std::snprintf(b, sizeof b, "%.1f oct", vj::depthOct(plain)); break;
        case P_MIX: std::snprintf(b, sizeof b, "%.0f %%", plain * 10); break;
        default:
            if (index < NPARAMS && !PARAMS[index].nopts) { std::snprintf(b, sizeof b, "%.1f", plain); break; }
            return false;
        }
        out = b;
        return true;
    }

private:
    vj::Engine* engine_ = nullptr;
};

PEDAL_PLUGIN_ENTRY(VcfJunoPlugin)

#ifdef BB_TEST
extern "C" MPC_EXPORT float vj_dbg_control(AEffect* e, int i)
{
    const vj::Controls& c = static_cast<VcfJunoPlugin*>(static_cast<mpc::Plugin*>(e->object))->dbgEngine().c;
    const float v[] = {c.cutoff, c.resonance, c.envAmount, c.lfoRate, c.lfoDepth, (float)c.mode, (float)c.model, (float)c.hpf, c.mix,
                       (float)c.effect, c.input, c.output, (float)c.quality, (float)c.mono};
    static_assert(sizeof v / sizeof v[0] == NPARAMS, "one value per circuit parameter");
    return i >= 0 && i < NPARAMS ? v[i] : -1;
}
#endif
