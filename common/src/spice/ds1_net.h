// Distortion pedal (DS-1 style, made-in-Japan version) for real time, split exactly at the op-amp (infinite input, zero output impedance):
//   A (dk::Engine): input buffer Q1, booster Q2, up to the op-amp's + input (p), with the pedal's own 4.5 V reference (10K / 10K / 47u)
//   B (lin::Engine): the op-amp gain stage, op-amp = transconductance into its dominant pole + an ideal buffer; the soft output limit is applied
//     after it by the caller (outside the loop: the same output once saturated)
//   C (dk::Engine): 2K2 + 0.47u into the clipping diodes, the tone network and pots, LEVEL, the output follower Q3
// Same elements and values as netlists/ds1.cir (sources there). Transistors Ebers-Moll, diodes ideal junctions (no series resistance, no charge).
#pragma once
#include "dk_circuit.h"
#include "lin_circuit.h"

namespace ds1 {

struct Params {
    double dist = 0.5, tone = 0.5, level = 0.5;   // pot positions 0..1 (DIST full = most gain; TONE 0 = the low-pass end; LEVEL full = loudest)
    double bf = 300, is = 2e-14;                   // 2SC2240 / 2SC732 (generic NPN placeholder)
    double dIs = 2.52e-9, dN = 1.752;              // silicon clipping diodes (1N4148 model; the pedal's type to come)
    double vlim = 3.5;                             // op-amp output limit about 4.5 V (placeholder)
};

inline void ref45(dk::Circuit& c) { c.R("vdd", "v45", 10e3); c.R("v45", "0", 10e3); c.C("v45", "0", 47e-6); }

inline dk::Circuit stageA(const Params& p) {
    dk::Circuit c; ref45(c);
    c.R("in", "a1", 1e3); c.C("a1", "b1", 47e-9); c.R("b1", "v45", 470e3);
    c.Q("vdd", "b1", "e1", p.is, p.bf, 1.0, 1.0, 1.0, false); c.R("e1", "0", 10e3);
    c.C("e1", "s6", 0.47e-6); c.R("s6", "v45", 100e3); c.C("s6", "b2", 47e-9);
    c.R("b2", "0", 100e3); c.R("c2", "b2", 470e3); c.C("c2", "b2", 250e-12); c.R("vdd", "c2", 10e3);
    c.Q("c2", "b2", "e2", p.is, p.bf, 1.0, 1.0, 1.0, true); c.R("e2", "0", 22);
    c.C("c2", "p", 0.47e-6); c.R("p", "v45", 100e3);
    return c;
}

// the real-time split of A and C (the followers are linear at the pedal's levels; checked: tests/ds1_check.cpp against the all-DK version):
//   A1 (lin): input network + Q1 small-signal (ngspice op point: Ic 0.334 mA, gm 12.9 mS, beta 300), output e1 unloaded
//   A2 (dk):  Q1's emitter as a source behind its ~80 R output resistance -> C2 ... Q2 ... -> p
//   C1 (dk):  the diodes, tone, LEVEL, down to Q3's base (loaded by 1M || beta x 1K = 198K); out = 0.879 x v(b3x) (ngspice: Q3 + the output network)
constexpr double kQ3Gain = 0.8794;

inline lin::Circuit stageA1(const Params& p) {
    lin::Circuit c; const double gm = 12.9e-3;
    c.R("in", "a1", 1e3); c.C("a1", "b1", 47e-9); c.R("b1", "0", 470e3);
    c.Qss("0", "b1", "e1", gm, gm / p.bf, 0, 0, 0); c.R("e1", "0", 10e3);
    return c;
}

// A2 and C1 have no 4.5 V reference network: in the signal (deviation) domain it is an AC ground (47u), and its DC level only sets coupling capacitors'
// charges; the diodes and tone network return to 0 V here (the clipping node's DC is 0 V either way). The diode pair is one element (Dpair).
inline dk::Circuit stageA2(const Params& p) {
    dk::Circuit c;
    c.R("in", "e1", 80); c.C("e1", "s6", 0.47e-6); c.R("s6", "0", 100e3); c.C("s6", "b2", 47e-9);
    c.R("b2", "0", 100e3); c.R("c2", "b2", 470e3); c.C("c2", "b2", 250e-12); c.R("vdd", "c2", 10e3);
    c.Q("c2", "b2", "e2", p.is, p.bf, 1.0, 1.0, 1.0, true); c.R("e2", "0", 22);
    c.C("c2", "p", 0.47e-6); c.R("p", "0", 100e3);
    return c;
}

inline dk::Circuit stageC1(const Params& p) {
    dk::Circuit c;
    const double t = std::min(1.0, std::max(0.0, p.tone)), l = std::min(1.0, std::max(0.0, p.level));
    c.R("in", "k1", 2.2e3); c.C("k1", "dn", 0.47e-6);
    c.Dpair("dn", "0", p.dIs, p.dN); c.C("dn", "0", 10e-9);
    c.R("dn", "tl", 6.8e3); c.C("tl", "0", 100e-9);
    c.C("dn", "th1", 22e-9); c.R("th1", "th", 2.2e3); c.R("th", "0", 6.8e3);
    c.R("th", "tw", 20e3 * (1 - t) + 1); c.R("tw", "tl", 20e3 * t + 1);
    c.R("tw", "lw", 100e3 * (1 - l) + 1); c.R("lw", "0", 100e3 * l + 1);
    c.R("lw", "b3", 10e3); c.C("b3", "b3x", 47e-9); c.R("b3x", "0", 198e3);
    return c;
}

inline lin::Circuit stageB(const Params& p) {     // input "in" = the + input (deviation), output "o" (deviation, before the limit)
    lin::Circuit c; const double d = std::min(1.0, std::max(0.0, p.dist));
    c.G("0", "x", "in", "n", 1e-3); c.R("x", "0", 1e8); c.C("x", "0", 159e-12);   // gain 1e5, pole 10 Hz (1 MHz GBW)
    c.G("0", "o", "x", "0", 1e3); c.R("o", "0", 1e-3);                            // ideal buffer
    c.R("w", "n", 100e3); c.R("o", "w", 100e3 * d + 1); c.R("w", "d47", 100e3 * (1 - d) + 1);
    c.R("d47", "d47b", 4.7e3); c.C("d47b", "0", 0.47e-6); c.C("w", "o", 250e-12);
    return c;
}

inline dk::Circuit stageC(const Params& p) {     // input "in" = the op-amp output (deviation), output node "out"
    dk::Circuit c; ref45(c);
    const double t = std::min(1.0, std::max(0.0, p.tone)), l = std::min(1.0, std::max(0.0, p.level));
    c.R("in", "k1", 2.2e3); c.C("k1", "dn", 0.47e-6);
    c.D("dn", "v45", p.dIs, p.dN); c.D("v45", "dn", p.dIs, p.dN); c.C("dn", "v45", 10e-9);
    c.R("dn", "tl", 6.8e3); c.C("tl", "v45", 100e-9);
    c.C("dn", "th1", 22e-9); c.R("th1", "th", 2.2e3); c.R("th", "v45", 6.8e3);
    c.R("th", "tw", 20e3 * (1 - t) + 1); c.R("tw", "tl", 20e3 * t + 1);
    c.R("tw", "lw", 100e3 * (1 - l) + 1); c.R("lw", "v45", 100e3 * l + 1);
    c.R("lw", "b3", 10e3); c.C("b3", "b3x", 47e-9); c.R("b3x", "v45", 1e6);
    c.Q("vdd", "b3x", "e3", p.is, 250, 1.0, 1.0, 1.0, false); c.R("e3", "0", 1e3);
    c.R("e3", "o1", 10e3); c.C("o1", "out", 1e-6); c.R("out", "0", 100e3);
    return c;
}

// the op-amp's output limit, applied after the linear loop: the loop holds the output linear until it saturates, so the limit is linear to
// 90 % of VLIM and then bends into VLIM over the last 10 % (an in-loop limit seen from outside)
inline double opLimit(double v, double vlim) {
    const double a = std::fabs(v), k = 0.9 * vlim;
    if (a <= k) return v;
    return std::copysign(k + (vlim - k) * std::tanh((a - k) / (vlim - k)), v);
}

} // namespace ds1
