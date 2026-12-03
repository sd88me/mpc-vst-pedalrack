// MRF-105: the native MPC front end (common/src/pedal_plugin.h) around the circuit model (engine.h).
// The MF-105 has no MIDI; its expression-pedal inputs are the MPC's automation and Q-Links here, its TAP/STEP input the
// TAP button. A preset holds the sound: not OUTPUT or the EFFECT switch.
#define USER_PRESETS_MAGIC "M105PRESETS 1"
#include "params.h"
#include "presets.h"

#include "pedal_plugin.h"

#include "engine.h"

#define BB_FOURCC(...) MPC_FOURCC(__VA_ARGS__) // (expands BB_UID first)
#ifndef BB_NAME
#define BB_NAME "MRF-105 Filter Array"
#endif
#ifndef BB_UID
#define BB_UID 'M', '1', '0', '5' // released identity: never change. The beta build passes its own (build.sh).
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

class Mrf105Plugin : public pedal::PluginBase
{
public:
    Mrf105Plugin() : PluginBase(makeInfo(), "mrf105")
    {
        engine_ = new mrf::Engine();
        init();
    }
    ~Mrf105Plugin() override
    {
        stopWorker();
        delete engine_;
    }

#ifdef BB_TEST
    const mrf::Engine& dbgEngine() const { return *engine_; }
#endif

protected:
    void toEngine(int i, float v) override
    {
        mrf::Controls& c = engine_->c;
        const int k = (int)std::lround(v);
        if (i >= P_SLIDER_1 && i <= P_SLIDER_8) { c.slider[i - P_SLIDER_1] = v; return; }
        switch (i)
        {
        case P_PATTERN: c.pattern = k; break;
        case P_BANK: c.bank = k; break;
        case P_ENVELOPE: c.envelope = v; break;
        case P_RATE: c.rate = v; break;
        case P_MIX: c.mix = v; break;
        case P_DRIVE: c.drive = v; break;
        case P_OUTPUT: c.output = v; break;
        case P_SWEEP: c.sweep = v; break;
        case P_EFFECT: c.effect = k; break;
        case P_OUTPUTS: c.stereo = k; break;
        case P_SYNC: c.sync = k; break;
        case P_DIV: c.div = k; break;
        default: break;
        }
    }
    void enginePrepare(double sampleRate) override { engine_->prepare(sampleRate); }
    void engineSettle() override { engine_->settle(); }
    void engineProcess(const float* inL, const float* inR, float* outL, float* outR, int n, const pedal::HostTime& ht) override
    {
        if (tapCancel_.exchange(false)) engine_->cancelTap();
        engine_->process(inL, inR, outL, outR, n, ht);
        tapped_.store(engine_->tappedSteps());
    }
    void onTap() override { engine_->tap(); }
    void onParam(int index) override
    {
        if (index == P_RATE) tapCancel_.store(true); // turning RATE gives the rate back to the knob, as the hardware's lamp shows
    }

    bool readout(int index, float plain, std::string& out) override
    {
        char b[48];
        if (index == P_RATE)
        {
            if (std::lround(get(P_SYNC)) == 1)
                std::snprintf(b, sizeof b, "SYNC %s", pedal::kDivNames[pedal::clamp((int)std::lround(get(P_DIV)), 0, pedal::kDivs - 1)]);
            else if (tapped_.load() > 0)
                std::snprintf(b, sizeof b, "TAP %.1f/s", tapped_.load());
            else
                std::snprintf(b, sizeof b, "%.1f steps/s", mrf::stepsPerSecond(plain));
            out = b;
            return true;
        }
        if (index == P_PATTERN)
        {
            const int p = pedal::clamp((int)std::lround(plain), 0, 11), bank = pedal::clamp((int)std::lround(get(P_BANK)), 0, 1);
            std::snprintf(b, sizeof b, "%d %s", p + 1, mrf::kPatterns[bank * 12 + p].name);
            out = b;
            return true;
        }
        if (index == P_SWEEP)
        {
            if (std::lround(get(P_BANK)) == 1)
                std::snprintf(b, sizeof b, "LFO x%.2f", std::exp2((plain - 5.0) / 2.5));
            else
                std::snprintf(b, sizeof b, "SHIFT +%.0f%%", 100 * (mrf::centreHz(0, plain / 10.0) / mrf::centreHz(0, 0) - 1));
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
    // RATE's, PATTERN's and LFO/SWEEP's texts depend on SYNC, the division, TAP and the bank
    long long readoutSig() override
    {
        return std::lround(get(P_SYNC)) | std::lround(get(P_DIV)) << 1 | std::lround(get(P_BANK)) << 6 |
               (long long)(tapped_.load() > 0 ? std::lround(tapped_.load() * 10) + 1 : 0) << 7;
    }

private:
    mrf::Engine* engine_ = nullptr;
    std::atomic<bool> tapCancel_{false};
    std::atomic<double> tapped_{0};
};

PEDAL_PLUGIN_ENTRY(Mrf105Plugin)

#ifdef BB_TEST
// the circuit's value of parameter i (host_test.cpp)
extern "C" MPC_EXPORT float mrf_dbg_control(AEffect* e, int i)
{
    const mrf::Controls& c = static_cast<Mrf105Plugin*>(static_cast<mpc::Plugin*>(e->object))->dbgEngine().c;
    const float v[] = {c.slider[0], c.slider[1], c.slider[2], c.slider[3], c.slider[4], c.slider[5], c.slider[6], c.slider[7],
                       (float)c.pattern, (float)c.bank, c.envelope, c.rate, c.mix, c.drive, c.output, c.sweep, (float)c.effect,
                       (float)c.stereo, (float)c.sync, (float)c.div};
    static_assert(sizeof v / sizeof v[0] == NPARAMS, "one value per circuit parameter");
    return i >= 0 && i < NPARAMS ? v[i] : -1;
}
extern "C" MPC_EXPORT double mrf_dbg_steps(AEffect* e) { return static_cast<Mrf105Plugin*>(static_cast<mpc::Plugin*>(e->object))->dbgEngine().steps(); }
#endif
