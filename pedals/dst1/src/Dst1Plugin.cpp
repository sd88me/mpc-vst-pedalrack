// DST-1: the native MPC front end (common/src/pedal_plugin.h) around the DS-1 circuit (engine.h).
// A preset holds the sound (the three knobs and INPUT): not the OUTPUT trim, the EFFECT switch, QUALITY or CHANNELS.
#define USER_PRESETS_MAGIC "D001PRESETS 1"
#include "params.h"
#include "presets.h"

#include "pedal_plugin.h"

#include "engine.h"

#define BB_FOURCC(...) MPC_FOURCC(__VA_ARGS__) // (expands BB_UID first)
#ifndef BB_NAME
#define BB_NAME "Distortion DST-1"
#endif
#ifndef BB_UID
#define BB_UID 'D', '0', '0', '1' // released identity: never change. The beta build passes its own (build.sh).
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

class Dst1Plugin : public pedal::PluginBase
{
public:
    Dst1Plugin() : PluginBase(makeInfo(), "dst1")
    {
        engine_ = new dst::Engine();
        init();
    }
    ~Dst1Plugin() override
    {
        stopWorker();
        delete engine_;
    }

#ifdef BB_TEST
    const dst::Engine& dbgEngine() const { return *engine_; }
#endif

protected:
    void toEngine(int i, float v) override
    {
        dst::Controls& c = engine_->c;
        const int k = (int)std::lround(v);
        switch (i)
        {
        case P_DIST: c.dist = v; break;
        case P_TONE: c.tone = v; break;
        case P_LEVEL: c.level = v; break;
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
        if (index == P_INPUT || index == P_OUTPUT)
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
    dst::Engine* engine_ = nullptr;
};

PEDAL_PLUGIN_ENTRY(Dst1Plugin)

#ifdef BB_TEST
// the circuit's value of parameter i (host_test.cpp)
extern "C" MPC_EXPORT float dst_dbg_control(AEffect* e, int i)
{
    const dst::Controls& c = static_cast<Dst1Plugin*>(static_cast<mpc::Plugin*>(e->object))->dbgEngine().c;
    const float v[] = {c.dist, c.tone, c.level, (float)c.effect, c.input, c.output, (float)c.quality, (float)c.mono};
    static_assert(sizeof v / sizeof v[0] == NPARAMS, "one value per circuit parameter");
    return i >= 0 && i < NPARAMS ? v[i] : -1;
}
#endif
