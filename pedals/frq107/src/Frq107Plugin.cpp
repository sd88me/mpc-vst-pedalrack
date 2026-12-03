// FRQ-107: the native MPC front end (common/src/pedal_plugin.h) around the circuit model (engine.h). MIDI notes set the
// VCO's frequency (the hardware's 1 V/oct FREQ input with a MIDI-to-CV converter) until FREQ moves. A preset holds the
// sound: not OUTPUT, the EFFECT switch or MIDI NOTES.
#define USER_PRESETS_MAGIC "F107PRESETS 1"
#include "params.h"
#include "presets.h"

#include "pedal_plugin.h"

#include "engine.h"

#define BB_FOURCC(...) MPC_FOURCC(__VA_ARGS__) // (expands BB_UID first)
#ifndef BB_NAME
#define BB_NAME "FRQ-107 Sync Oscillator"
#endif
#ifndef BB_UID
#define BB_UID 'F', '1', '0', '7' // released identity: never change. The beta build passes its own (build.sh).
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
    i.wantsMidi = true; // notes set the VCO's frequency
    i.numInputs = 2;
    i.numOutputs = 2;
    return i;
}

} // namespace

class Frq107Plugin : public pedal::PluginBase
{
public:
    Frq107Plugin() : PluginBase(makeInfo(), "frq107")
    {
        engine_ = new frq::Engine();
        init();
    }
    ~Frq107Plugin() override
    {
        stopWorker();
        delete engine_;
    }

#ifdef BB_TEST
    const frq::Engine& dbgEngine() const { return *engine_; }
#endif

protected:
    void toEngine(int i, float v) override
    {
        frq::Controls& c = engine_->c;
        const int k = (int)std::lround(v);
        switch (i)
        {
        case P_FREQ: if (v != c.freq) engine_->cancelNote(); c.freq = v; break; // FREQ takes the VCO back from a MIDI note
        case P_WAVE: c.wave = v; break;
        case P_ENV: c.envAmount = v; break;
        case P_FM: c.fmAmount = v; break;
        case P_MIX: c.mix = v; break;
        case P_DRIVE: c.drive = v; break;
        case P_OUTPUT: c.output = v; break;
        case P_SYNC: c.sync = k; break;
        case P_EFFECT: c.effect = k; break;
        case P_NOTES: c.notes = k; break;
        default: break;
        }
    }
    void enginePrepare(double sampleRate) override { engine_->prepare(sampleRate); }
    void engineSettle() override { engine_->settle(); }
    void engineProcess(const float* inL, const float* inR, float* outL, float* outR, int n, const pedal::HostTime&) override
    {
        engine_->process(inL, inR, outL, outR, n);
    }
    void onMidi(const mpc::MidiEvent& e) override
    {
        if (e.size >= 3 && (e.data[0] & 0xF0) == 0x90 && e.data[2] > 0) engine_->note(e.data[1]);
    }

    bool readout(int index, float plain, std::string& out) override
    {
        char b[48];
        if (index == P_FREQ)
        {
            const double hz = frq::freqHz(plain);
            std::snprintf(b, sizeof b, hz < 1000 ? "%.0f Hz" : "%.2f kHz", hz < 1000 ? hz : hz / 1000);
            out = b;
            return true;
        }
        if (index == P_WAVE)
        {
            static const char* const names[] = {"TRI", "TRI/SAW", "SAW", "SAW/SQR", "SQUARE", "PULSE"};
            const double w = pedal::clamp((double)plain, 0.0, 10.0) / 10.0;
            const int k = w < 0.08 ? 0 : w < 0.27 ? 1 : w < 0.4 ? 2 : w < 0.6 ? 3 : w < 0.72 ? 4 : 5;
            out = names[k];
            return true;
        }
        if (index == P_DRIVE)
        {
            std::snprintf(b, sizeof b, "%+.1f dB", 20 * std::log10(0.5 * frq::driveGain(plain)));
            out = b;
            return true;
        }
        if (index == P_OUTPUT)
        {
            const double g = frq::outputGain(plain);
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

private:
    frq::Engine* engine_ = nullptr;
};

PEDAL_PLUGIN_ENTRY(Frq107Plugin)

#ifdef BB_TEST
// the circuit's value of parameter i (host_test.cpp)
extern "C" MPC_EXPORT float frq_dbg_control(AEffect* e, int i)
{
    const frq::Controls& c = static_cast<Frq107Plugin*>(static_cast<mpc::Plugin*>(e->object))->dbgEngine().c;
    const float v[] = {c.freq, c.wave, c.envAmount, c.fmAmount, c.mix, c.drive, c.output, (float)c.sync, (float)c.effect, (float)c.notes};
    static_assert(sizeof v / sizeof v[0] == NPARAMS, "one value per circuit parameter");
    return i >= 0 && i < NPARAMS ? v[i] : -1;
}
extern "C" MPC_EXPORT double frq_dbg_hz(AEffect* e) { return static_cast<Frq107Plugin*>(static_cast<mpc::Plugin*>(e->object))->dbgEngine().vcoHz(); }
#endif
