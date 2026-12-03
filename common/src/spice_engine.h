// The plugin side shared by the units moved in from Analog Spice (DST-1, TS808, VCF-101, VCF-JUNO, VCF-PROFIT): their circuits are
// solved by the Analog Spice solvers (common/src/spice/), and a change of a control that alters the circuit's matrices rebuilds a part of it on
// this engine's own worker thread, handed to the audio thread through a ready flag (no lock, no allocation on the audio thread).
//
//  in -> INPUT trim -> the unit (Unit::sample, at the host rate; the unit oversamples itself) -> OUTPUT trim -> out
//  BYPASS: true bypass with a 5 ms crossfade; bypassed, the output is the input, bit for bit, and the unit rests.
//  MONO: L+R (halved) through the left circuit, its output on both sides.
//
// A Unit provides:
//   struct Controls;                    the panel's values (plus input, output, effect, quality, mono)
//   void prepare(double rate, const Controls&);           audio thread (also before the worker starts): build everything
//   void reset();                                          the state to rest
//   bool rebuild(const Controls&);                         worker: build what changed into its slots; true when something is ready
//   void adopt();                                          audio thread: take what rebuild() built (only after it returned true)
//   double sample(int ch, double x, double gi, const Controls&);  audio thread: one sample; x the input, gi the INPUT gain (smoothed), the
//                                                          result in full scale before OUTPUT (a filter uses gi as its DRIVE and scales back)
#pragma once

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <mutex>
#include <thread>

namespace spice {

template <class Unit>
class Engine
{
public:
    typename Unit::Controls c;
    Unit unit;

    ~Engine() { stop(); }

    void prepare(double rate)
    {
        stop();
        rate_ = rate;
        unit.prepare(rate, c);
        shared_ = c;
        fade_ = c.effect ? 1.0 : 0.0;
        gi_ = db(c.input);
        go_ = db(c.output);
        asleep_ = !c.effect;
        start();
    }
    // On resume and after a state load (not in the middle of audio): the circuit is rebuilt for the controls now, at once.
    void settle()
    {
        stop();
        if (unit.rebuild(c)) unit.adopt();
        shared_ = c;
        start();
        fade_ = c.effect ? 1.0 : 0.0;
        gi_ = db(c.input);
        go_ = db(c.output);
    }

    void process(const float* inL, const float* inR, float* outL, float* outR, int n)
    {
        if (mu_.try_lock())   // the worker holds it only to copy: try_lock keeps the audio thread wait-free
        {
            shared_ = c;
            mu_.unlock();
        }
        if (ready_.load(std::memory_order_acquire))
        {
            unit.adopt();
            ready_.store(false, std::memory_order_release);
        }
        const double step = 1.0 / (0.005 * rate_);
        const double ti = db(c.input), to = db(c.output), k = 1.0 - std::exp(-1.0 / (0.01 * rate_));
        const double target = c.effect ? 1.0 : 0.0;
        if (fade_ == 0.0 && target == 0.0)
        {
            if (!asleep_) { unit.reset(); asleep_ = true; }
            for (int i = 0; i < n; ++i) { const float l = inL[i], r = inR[i]; outL[i] = l; outR[i] = r; }
            return;
        }
        asleep_ = false;
        for (int i = 0; i < n; ++i)
        {
            const float xl = inL[i], xr = inR[i];
            gi_ += k * (ti - gi_);
            go_ += k * (to - go_);
            fade_ = target > fade_ ? std::min(target, fade_ + step) : std::max(target, fade_ - step);
            double yl, yr;
            if (c.mono)
                yl = yr = run(0, 0.5 * (double(xl) + xr)) * go_;
            else
            {
                yl = run(0, double(xl)) * go_;
                yr = run(1, double(xr)) * go_;
            }
            outL[i] = float(fade_ * yl + (1.0 - fade_) * xl);
            outR[i] = float(fade_ * yr + (1.0 - fade_) * xr);
        }
    }

    bool asleep() const { return asleep_; }

private:
    static double db(double d) { return std::pow(10.0, d / 20.0); }
    double run(int ch, double x)
    {
        double y = unit.sample(ch, x, gi_, c);
        if (!(std::fabs(y) < 1e3)) { unit.reset(); y = 0.0; }
        return y;
    }

    void start()
    {
        run_.store(true);
        worker_ = std::thread([this] {
            while (run_.load())
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(8));
                if (ready_.load(std::memory_order_acquire)) continue;
                typename Unit::Controls now;
                {
                    std::lock_guard<std::mutex> g(mu_);
                    now = shared_;
                }
                if (unit.rebuild(now)) ready_.store(true, std::memory_order_release);
            }
        });
    }
    void stop()
    {
        run_.store(false);
        if (worker_.joinable()) worker_.join();
        ready_.store(false);
    }

    double rate_ = 48000, fade_ = 1, gi_ = 1, go_ = 1;
    bool asleep_ = false;
    typename Unit::Controls shared_;   // the audio thread's controls for the worker (mu_)
    std::atomic<bool> ready_{false}, run_{false};
    std::mutex mu_;
    std::thread worker_;
};

} // namespace spice
