// Four-pole OTA-C filters as circuits, solved per sample (trapezoidal rule, Newton on the four capacitor voltages).
// Two models, both transcribed from the project's own SPICE netlists in ~/mpc-vst-profit5/circuits (MIT):
//   kSsm2040: vcf2040.cir  - four cells I = -Iabc tanh(u / 2Vt) into 1 nF, unity buffers, 10k / 10k / 200 ohm networks, swing limit (+-1 V),
//                            the x20 current-to-voltage stage, the 15.9 Hz high-pass, the resonance VCA (I = Ic h / 14 V) into stage 1.
//   kCem3320: vcf3320.cir  - four current-in cells -a Iref tanh(i / Iref) into 150 pF, 100k || 1M feedback, 91k coupling, +-6 V swing,
//                            the 2.2 uF / 68k high-pass, x3.4 stage (+-13.5 V), the Q network (51k, 3.6k, 3k + 10 uF) and the Q VCA.
//   kJuno:    an IR3109-style cascade (68k / 68k / 560 ohm networks, 240 pF + 2.65 pF of pin capacitance as in the Lemus model of that chip) with the
//             Juno-style resonance: a differential-pair OTA whose inputs see the source and the filter output, I = (k / Rd) V0 tanh((rho Vin - OUT4) / V0)
//             into stage 1. INFERRED topology (the Juno-106's filter is a custom chip with no published internals; the structure and rho follow the KR-106
//             emulation's reading of it, k is that emulation's hardware-fitted resonance law): see docs/ota-filter-model.md.
// The cutoff enters as a number per sample (iabc, or a), the resonance as ic / icr: no matrix to rebuild, so both can be modulated at audio rate.
// Every constant that is an assumption in those netlists (where the swing limit acts, the soft limit of the 3320 cell) is the netlist's.
#pragma once
#include <cmath>
#include <algorithm>

namespace ota {

enum Model { kSsm2040 = 0, kCem3320 = 1, kJuno = 2 };

struct Filter {
    Model model = kSsm2040;
    double T = 1.0 / 48000.0;          // time step of the solver (s)
    double cutoffParam = 10.28e-6;     // 2040: Iabc (A); 3320: a (the cells' gain)
    double resParam = 0.0;             // 2040: Ic (A); 3320: Icr (A)
    int newtonIts = 0, fails = 0; double itsSum = 0; long count = 0;

    // state
    double v[4] = {0, 0, 0, 0};        // the four capacitor voltages (= the buffered outputs)
    double iOld[4] = {0, 0, 0, 0};     // capacitor currents at the previous step
    double vcHp = 0, iHp = 0;          // the high-pass capacitor (C413 or C4165): voltage, current
    double vcQ = 0, iQ = 0;            // 3320 only: C4146 (10 uF) in the Q input network: voltage, current

    static constexpr double Vt = 0.025693;

    void reset() { for (int k = 0; k < 4; ++k) v[k] = iOld[k] = 0; vcHp = iHp = vcQ = iQ = 0; }
    double out() const { return v[3]; }

    // ---- the part of the loop that depends on v4: returns the current injected into stage 1 and its slope with respect to v4 ----
    // (also the new high-pass states if requested)
    struct Fb { double iInj, dI; double h, vcHpNew, iHpNew, vcQNew, iQNew; };

    Fb feedback(double v4, double iin) const {
        Fb f{};
        if (model == kJuno) {
            const double Rd = 68e3, V0 = 3.47, rho = 0.458;
            double th = std::tanh((rho * Rd * iin - v4) / V0);
            f.iInj = resParam / Rd * V0 * th; f.dI = -resParam / Rd * (1 - th * th);
            f.h = 0; f.vcHpNew = 0; f.iHpNew = 0;
        } else if (model == kSsm2040) {
            const double C = 0.1e-6, R = 100e3, beta = T / (2 * C * R);
            double F = -20.0 * v4, dF = -20.0;
            if (F > 13.5) { F = 13.5; dF = 0; } else if (F < -13.5) { F = -13.5; dF = 0; }
            // C413 between F and h, R471 from h to ground: F - h = vc, trapezoid on vc with i = h / R
            double h = (F - vcHp - (T / (2 * C)) * iHp) / (1 + beta), dh = dF / (1 + beta);
            f.h = h; f.vcHpNew = F - h; f.iHpNew = h / R;
            f.iInj = resParam * h / 14.0; f.dI = resParam * dh / 14.0;
        } else {
            const double C = 2.2e-6, R = 68e3, beta = T / (2 * C * R);
            double h = (v4 - vcHp - (T / (2 * C)) * iHp) / (1 + beta), dh = 1.0 / (1 + beta);
            f.h = h; f.vcHpNew = v4 - h; f.iHpNew = h / R;
            double vb = 3.4 * h, dvb = 3.4 * dh;
            if (vb > 13.5) { vb = 13.5; dvb = 0; } else if (vb < -13.5) { vb = -13.5; dvb = 0; }
            // Q network: vb -51k- q; q -3.6k- gnd; q -3k- (10 uF, trapezoid) -gnd
            const double Cq = 10e-6, Rs = 3e3, Rq = 3.6e3, Rb = 51e3, Rg = Rs + T / (2 * Cq);
            double D = 1.0 / Rb + 1.0 / Rq + 1.0 / Rg;
            double q = (vb / Rb + (vcQ + (T / (2 * Cq)) * iQ) / Rg) / D, dq = dvb / Rb / D;
            double ib = (q - vcQ - (T / (2 * Cq)) * iQ) / Rg;
            f.vcQNew = vcQ + (T / (2 * Cq)) * (iQ + ib); f.iQNew = ib;
            double g = 2.24e-3 / (resParam + 122.5e-6), x = q * g, th = std::tanh(x);
            f.iInj = -resParam * th; f.dI = -resParam * (1 - th * th) * g * dq;
        }
        return f;
    }

    // residual and Jacobian of the four trapezoid equations at the trial vector x, input current iin into stage 1
    void system(const double* x, double iin, double* r, double J[4][4], Fb* fbOut) const {
        const Fb fb = feedback(x[3], iin);
        double i[4], di[4][4] = {};   // capacitor currents and their derivatives with respect to the four voltages
        if (model != kCem3320) {
            const bool jn = model == kJuno;
            const double Ra = jn ? 68e3 : 10e3, Rg = jn ? 560.0 : 200.0, C = jn ? 242.65e-12 : 1e-9, gl = 1e-2, lim = jn ? 2.5 : 1.0;
            const double g1 = 1.0 / Ra + 1.0 / Rg, g2 = 2.0 / Ra + 1.0 / Rg;
            double iin1 = iin + fb.iInj;
            double u[4], du[4][4] = {};
            u[0] = (x[0] / Ra + iin1) / g1; du[0][0] = 1.0 / Ra / g1; du[0][3] = fb.dI / g1;
            for (int k = 1; k < 4; ++k) { u[k] = (x[k - 1] / Ra + x[k] / Ra) / g2; du[k][k - 1] = du[k][k] = 1.0 / Ra / g2; }
            for (int k = 0; k < 4; ++k) {
                double th = std::tanh(u[k] / (2 * Vt)), s = (1 - th * th) / (2 * Vt);
                double leak = x[k] > lim ? (x[k] - lim) * gl : (x[k] < -lim ? (x[k] + lim) * gl : 0.0);
                double dleak = std::fabs(x[k]) > lim ? gl : 0.0;
                i[k] = -cutoffParam * th - leak;
                for (int j = 0; j < 4; ++j) di[k][j] = -cutoffParam * s * du[k][j];
                di[k][k] -= dleak;
            }
            const double h = T / (2 * C);
            for (int k = 0; k < 4; ++k) { r[k] = x[k] - v[k] - h * (i[k] + iOld[k]); for (int j = 0; j < 4; ++j) J[k][j] = (k == j) - h * di[k][j]; }
        } else {
            const double Gf = 1.0 / 100e3 + 1.0 / 1e6, Gc = 1.0 / 91e3, C = 150e-12, iref = 63e-6, gl = 1e-2, lim = 6.0;
            double in[4], din[4][4] = {};
            in[0] = Gf * x[0] + iin + fb.iInj; din[0][0] = Gf; din[0][3] = fb.dI;
            for (int k = 1; k < 4; ++k) { in[k] = Gf * x[k] + Gc * x[k - 1]; din[k][k] = Gf; din[k][k - 1] = Gc; }
            for (int k = 0; k < 4; ++k) {
                double th = std::tanh(in[k] / iref), s = 1 - th * th;
                double leak = x[k] > lim ? (x[k] - lim) * gl : (x[k] < -lim ? (x[k] + lim) * gl : 0.0);
                double dleak = std::fabs(x[k]) > lim ? gl : 0.0;
                i[k] = -cutoffParam * iref * th - leak;
                for (int j = 0; j < 4; ++j) di[k][j] = -cutoffParam * s * din[k][j];
                di[k][k] -= dleak;
            }
            const double h = T / (2 * C);
            for (int k = 0; k < 4; ++k) { r[k] = x[k] - v[k] - h * (i[k] + iOld[k]); for (int j = 0; j < 4; ++j) J[k][j] = (k == j) - h * di[k][j]; }
        }
        // the currents themselves for the state update
        for (int k = 0; k < 4; ++k) iNew_[k] = i[k];
        if (fbOut) *fbOut = fb;
    }
    mutable double iNew_[4];

    static bool solve4(double A[4][4], double* b) {   // in place Gaussian elimination, partial pivoting
        for (int c = 0; c < 4; ++c) {
            int p = c; for (int r = c + 1; r < 4; ++r) if (std::fabs(A[r][c]) > std::fabs(A[p][c])) p = r;
            if (std::fabs(A[p][c]) < 1e-300) return false;
            if (p != c) { for (int j = 0; j < 4; ++j) std::swap(A[p][j], A[c][j]); std::swap(b[p], b[c]); }
            for (int r = c + 1; r < 4; ++r) { double m = A[r][c] / A[c][c]; for (int j = c; j < 4; ++j) A[r][j] -= m * A[c][j]; b[r] -= m * b[c]; }
        }
        for (int c = 3; c >= 0; --c) { double s = b[c]; for (int j = c + 1; j < 4; ++j) s -= A[c][j] * b[j]; b[c] = s / A[c][c]; }
        return true;
    }

    // one time step with the input current iin (A) into stage 1; returns the last stage's voltage
    double process(double iin) {
        double x[4]; for (int k = 0; k < 4; ++k) x[k] = v[k] + extrap * (v[k] - vPrev_[k]);
        double r[4], J[4][4]; Fb fb{}; double ic[4];
        system(x, iin, r, J, &fb); for (int k = 0; k < 4; ++k) ic[k] = iNew_[k];
        double rn = 0; for (int k = 0; k < 4; ++k) rn = std::max(rn, std::fabs(r[k]));
        const double lim = model == kCem3320 ? 6.0 : (model == kJuno ? 2.5 : 1.0), tol = 1e-10 * lim;
        int it = 0; bool ok = rn < tol;
        for (; !ok && it < 40; ++it) {
            double d[4]; for (int k = 0; k < 4; ++k) d[k] = -r[k];
            double A[4][4]; for (int a = 0; a < 4; ++a) for (int b = 0; b < 4; ++b) A[a][b] = J[a][b];
            if (!solve4(A, d)) break;
            // damped step: halve until the residual does not grow (the tanh and the limits are monotone, so a few halvings at most)
            double lam = 1.0, xn[4], rr[4], JJ[4][4]; Fb fbn{}; double m = 0;
            for (int h = 0; h < 12; ++h) {
                for (int k = 0; k < 4; ++k) xn[k] = x[k] + lam * d[k];
                system(xn, iin, rr, JJ, &fbn);
                m = 0; for (int k = 0; k < 4; ++k) m = std::max(m, std::fabs(rr[k]));
                if (m < rn || h == 11) break;
                lam *= 0.5;
            }
            for (int k = 0; k < 4; ++k) { x[k] = xn[k]; r[k] = rr[k]; ic[k] = iNew_[k]; for (int j = 0; j < 4; ++j) J[k][j] = JJ[k][j]; }
            fb = fbn; rn = m; ok = rn < tol;
        }
        if (!ok) ++fails;
        newtonIts = it; itsSum += it; ++count;
        for (int k = 0; k < 4; ++k) { vPrev_[k] = v[k]; v[k] = x[k]; iOld[k] = ic[k]; }
        vcHp = fb.vcHpNew; iHp = fb.iHpNew; if (model == kCem3320) { vcQ = fb.vcQNew; iQ = fb.iQNew; }
        uLast = iin + fb.iInj;
        return v[3];
    }
    double uLast = 0;                  // the current into stage 1 at the last step: the source plus the resonance injection (the "summed input" of pole mixing)

    // ---- pole mixing (an extra beyond the originals, as later instruments mixed these chips' stages): mode 0 LP 24, 1 LP 12, 2 BP, 3 HP 12, 4 HP 24.
    // g[k] = stage k's DC gain from the stage-1 input current (set by its resistor network, not by the cutoff: see calibrate()); the result is scaled
    // so that LP 24 is exactly v[3]. With one-pole stages H: LP12 = H^2 u, BP = 2 (H - H^2) u (unity peak), HP12 = (1 - H)^2 u, HP24 = (1 - H)^4 u.
    double mixOut(int mode, const double g[4]) const {
        if (mode <= 0) return v[3];
        const double u = uLast, y1 = v[0] / g[0], y2 = v[1] / g[1], y3 = v[2] / g[2], y4 = v[3] / g[3];
        double m;
        switch (mode) {
            case 1: m = y2; break;
            case 2: m = 2.0 * (y1 - y2); break;
            case 3: m = u - 2.0 * y1 + y2; break;
            default: m = u - 4.0 * y1 + 6.0 * y2 - 4.0 * y3 + y4; break;
        }
        return g[3] * m;
    }
    // the stages' DC gains for a model: a small constant current into stage 1, no resonance, until it settles
    static void calibrate(Model m, double g[4]) {
        Filter f; f.model = m; f.T = 1.0 / 96000.0; f.resParam = 0;
        f.cutoffParam = m == kSsm2040 ? 40e-6 : (m == kCem3320 ? 0.0857 * 4.0 : 20e-6);
        const double i0 = m == kCem3320 ? 1e-8 : 1e-7;
        for (int n = 0; n < 20000; ++n) f.process(i0);
        for (int k = 0; k < 4; ++k) g[k] = f.v[k] / i0;
    }
    double extrap = 0.0;               // start the Newton from v + extrap (v - vPrev)
    double vPrev_[4] = {0, 0, 0, 0};
};

}  // namespace ota
