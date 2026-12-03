// Overdrive pedal (Tube Screamer style, 1970s): the circuit as traced by S. Cerutti from a unit (hobbyist drawing, not a maker's schematic;
// private/schematics/refs_2026-11-27/ts-808.jpg, docs/ts808-model.md): input follower Q1, JRC4558 op-amp stage with the DRIVE pot and a silicon diode pair in
// its feedback, the 1K / 0.22u low-pass, the TONE stage (second op-amp), LEVEL and the output follower Q3. Solved in two exact parts (the op-amp's output
// is an ideal buffer, so they do not load each other):
//   A (lin::NLEngine): input network + Q1 small-signal + op-amp 1 with the diode pair in its feedback loop (two diode ports)
//   B (lin::Engine):   low-pass, op-amp 2 with the TONE pot, LEVEL, Q3 small-signal, the output network; load 10K
// Everything is in deviation form around the 4.5 V reference (an AC ground), the diode pair's DC is 0 V.
#pragma once
#include "lin_circuit.h"
#include "lin_nl.h"

namespace ts808 {

struct Params {
    double drive = 0.5, tone = 0.5, level = 0.5;      // pots 0..1 (DRIVE 500K linear taper "A" as drawn: 500KA is audio; see driveR), TONE 20K, LEVEL 100K
    double bf = 300, gm = 0.385e-3 / 0.025852;         // Q1 / Q3: beta, gm at about 0.385 mA ((4.5 - 0.65) V over 10K)
    double dIs = 2.52e-9, dN = 1.752;                  // 1N914 (the same values as the FET limiter's 1N4148-class diodes)
    double a0 = 1e5, gbw = 3e6;                        // JRC4558: open-loop gain 100 dB, gain-bandwidth 3 MHz
};
// DRIVE: 500K audio taper (the drawing says 500KA): 10 % of the resistance at half rotation
inline double driveR(double d) { d = std::min(1.0, std::max(0.0, d)); return 500e3 * (d < 0.5 ? 0.2 * d : 0.1 + 1.8 * (d - 0.5)); }

inline void opamp(lin::Circuit& c, const Params& p, const char* plus, const char* minus, const char* x, const char* out) {
    const double rx = 1e8, gm = p.a0 / rx; const double cx = 1.0 / (2 * M_PI * (p.gbw / p.a0) * rx);
    c.G("0", x, plus, minus, gm); c.R(x, "0", rx); c.C(x, "0", cx);
    c.G("0", out, x, "0", 1e3); c.R(out, "0", 1e-3);                  // ideal buffer
}

inline lin::Circuit stageA(const Params& p) {
    lin::Circuit c;
    c.C("in", "a1", 0.02e-6); c.R("a1", "b1", 1e3); c.R("b1", "0", 510e3);
    c.Qss("0", "b1", "e1", p.gm, p.gm / p.bf, 0, 0, 0); c.R("e1", "0", 10e3);
    c.C("e1", "p", 1e-6); c.R("p", "0", 10e3);
    opamp(c, p, "p", "n", "x", "o");
    c.R("n", "gb", 4.7e3); c.C("gb", "0", 0.047e-6);
    c.R("o", "f1", 51e3); c.R("f1", "n", driveR(p.drive) + 1.0); c.C("o", "n", 51e-12);
    return c;
}
inline std::vector<lin::NLEngine::PortSpec> portsA(const Params& p) {
    return {{lin::Port::Diode, "o", "n", "", p.dIs, p.dN * 0.025852, 0.9}, {lin::Port::Diode, "n", "o", "", p.dIs, p.dN * 0.025852, 0.9}};
}

inline lin::Circuit stageB(const Params& p) {
    lin::Circuit c; const double t = std::min(1.0, std::max(0.0, p.tone)), l = std::min(1.0, std::max(0.0, p.level));
    c.R("in", "t1", 1e3); c.R("t1", "0", 10e3); c.C("t1", "0", 0.22e-6);
    opamp(c, p, "t1", "n", "x", "o2");
    c.R("o2", "n", 1e3);                                                   // feedback
    // TONE: the 20K pot between the two inputs, wiper -> .22u -> 220 -> ground (0: the wiper at the + input, it shunts the highs; 1: at the - input, boosts)
    c.R("t1", "tw", 20e3 * t + 1); c.R("tw", "n", 20e3 * (1 - t) + 1); c.C("tw", "g2", 0.22e-6); c.R("g2", "0", 220);
    c.C("o2", "l1", 1e-6); c.R("l1", "lt", 1e3); c.R("lt", "lw", 100e3 * (1 - l) + 1); c.R("lw", "0", 100e3 * l + 1);
    c.C("lw", "b3", 0.1e-6); c.R("b3", "0", 510e3);
    c.Qss("0", "b3", "e3", p.gm, p.gm / p.bf, 0, 0, 0); c.R("e3", "0", 10e3);
    c.R("e3", "o3", 100); c.C("o3", "out", 10e-6); c.R("out", "0", 10e3);
    return c;
}

}  // namespace ts808
