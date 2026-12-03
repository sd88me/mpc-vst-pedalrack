// Linear network with a few nonlinear current ports, for real time: the DK method on top of lin::Circuit (R, C, L/K, VCCS) with more than one
// input. The linear part is reduced to its reactive states as in lin::Engine; each nonlinear port is a current between two nodes that depends on
// one or two node-pair control voltages. Per sample:
//   p = Gv [u; z]                      control voltages without the port currents
//   solve v = p + Dv f(v)              Newton in control-voltage space (one or two controls: closed form)
//   z' = F [u; z] + Fi f(v),  y = G [u; z] + Gi f(v)
// Port types:
//   Diode: anode a -> cathode b, I = IS (exp(v / nVt) - 1), control v = v(a) - v(b), continued linearly above vlin
//   Ekv:   symmetric FET channel a (drain) -> b (source), I = K [F(vgs - VTO) - F(vgd - VTO)], F(x) = ln^2(1 + exp(x / 2Ut)), K = 4 beta Ut^2:
//          the SPICE JFET's square law above pinch-off (both directions) and exponential below it (EKV form with slope factor 1); controls vgs, vgd
// Inputs: node "in" is input 0; more inputs are declared with Circuit::input(name) before the name is used (lin_circuit.h).
#pragma once
#include "lin_circuit.h"
#include "dk_math.h"
#include <cmath>
#include <string>
#include <vector>

namespace lin {

struct Port {
    enum Type { Diode, Ekv, Junction } type = Diode;
    int a = -1, b = -1, g = -1; double p[4] = {0, 0, 0, 0}; double vcrit = 0, v0 = 0, i0 = 0, inv = 0;   // junction: bias, bias current, 1 / nVt
    std::vector<std::pair<int, double>> inj;          // current injected into each node per unit of port current (Junction; Diode = {a: -1, b: +1})
};

class NLEngine {
public:
    // ports refer to node names of c; outs = node names to read; returns false on a singular system or an unknown node
    // Junction: control v = v(a) - v(b) about a DC bias v0 (p3): I = IS (exp((v + v0) / nVt) - exp(v0 / nVt)) (the deviation from the operating point),
    //   continued linearly above a total of p2; injections by node name (a transistor: forward junction b-e with {c: -1, b: -1/bf, e: 1 + 1/bf})
    struct PortSpec { Port::Type type; std::string a, b, g; double p0, p1, p2; double p3 = 0; std::vector<std::pair<std::string, double>> inj = {}; };
    bool build(Circuit c, double fs, const std::vector<PortSpec>& ports, const std::vector<std::string>& outs) {
        c_ = std::move(c); const double T = 1.0 / fs;
        auto nodeOf = [&](const std::string& s) -> int { if (s == "0" || s == "gnd") return Circuit::GND; return c_.node(s); };
        ports_.clear(); ctlA_.clear(); ctlB_.clear();
        for (auto& ps : ports) {
            Port q; q.type = ps.type; q.a = nodeOf(ps.a); q.b = nodeOf(ps.b); q.g = ps.g.empty() ? Circuit::GND : nodeOf(ps.g);
            if (ps.type == Port::Diode) { q.p[0] = ps.p0; q.p[1] = ps.p1; q.p[2] = ps.p2 > 0 ? ps.p2 : 0.9; ctlA_.push_back(q.a); ctlB_.push_back(q.b); q.inj = {{q.a, -1.0}, {q.b, 1.0}}; }
            else if (ps.type == Port::Junction) {
                q.p[0] = ps.p0; q.p[1] = ps.p1; q.p[2] = ps.p2 > 0 ? ps.p2 : 0.9; q.p[3] = ps.p3; ctlA_.push_back(q.a); ctlB_.push_back(q.b);
                for (auto& ij : ps.inj) q.inj.push_back({nodeOf(ij.first), ij.second});
            }
            else { q.p[0] = ps.p0; q.p[1] = ps.p1; q.p[2] = ps.p2; ctlA_.push_back(q.g); ctlB_.push_back(q.b); ctlA_.push_back(q.g); ctlB_.push_back(q.a); q.inj = {{q.a, -1.0}, {q.b, 1.0}}; }
            if (q.type != Port::Ekv) { q.vcrit = q.p[1] * std::log(q.p[1] / (1.41421356 * q.p[0])); q.v0 = q.type == Port::Junction ? q.p[3] : 0.0; q.inv = 1.0 / q.p[1]; q.i0 = q.p[0] * std::exp(q.v0 * q.inv); }
            ports_.push_back(q);
        }
        const int nn = c_.nn, nl = (int)c_.ls.size(), nc = (int)c_.cs.size(), ni = 1 + (int)c_.inputs.size(), np = (int)ports_.size();
        nz_ = nc + nl; ni_ = ni; np_ = np; m_ = (int)ctlA_.size(); T_ = T; const int nu = ni + nz_, nw = nu + np;
        Lm_.assign((size_t)nl * nl, 0.0);
        for (int j = 0; j < nl; ++j) Lm_[(size_t)j * nl + j] = c_.ls[j].l;
        for (auto& k : c_.ks) { const double v = k.k * std::sqrt(c_.ls[k.j1].l * c_.ls[k.j2].l); Lm_[(size_t)k.j1 * nl + k.j2] = v; Lm_[(size_t)k.j2 * nl + k.j1] = v; }
        std::vector<double> B;
        if (!assemble(false, B)) return false;
        auto inCol = [&](int n) { return n <= Circuit::IN ? Circuit::IN - n : -1; };
        auto vrow = [&](int n, std::vector<double>& row) { row.assign(nw, 0.0); if (inCol(n) >= 0) row[inCol(n)] = 1.0; else if (n >= 0) for (int k = 0; k < nw; ++k) row[k] = B[(size_t)n * nw + k]; };
        W_.assign((size_t)nz_ * nw, 0.0); std::vector<double> ra, rb;
        for (int i = 0; i < nc; ++i) {
            const auto& k = c_.cs[i]; const double g = 2.0 * k.c / T; vrow(k.a, ra); vrow(k.b, rb);
            for (int q = 0; q < nw; ++q) W_[(size_t)i * nw + q] = 2.0 * g * (ra[q] - rb[q]);
            W_[(size_t)i * nw + ni + i] -= 1.0;
        }
        for (int j = 0; j < nl; ++j) {
            const auto& l = c_.ls[j]; vrow(l.a, ra); vrow(l.b, rb);
            for (int q = 0; q < nw; ++q) {
                double v = ra[q] - rb[q];
                for (int k = 0; k < nl; ++k) v += 2.0 / T * Lm_[(size_t)j * nl + k] * B[(size_t)(nn + k) * nw + q];
                W_[(size_t)(nc + j) * nw + q] = v;
            }
        }
        C_.assign((size_t)m_ * nw, 0.0);
        for (int q = 0; q < m_; ++q) { vrow(ctlA_[q], ra); vrow(ctlB_[q], rb); for (int k = 0; k < nw; ++k) C_[(size_t)q * nw + k] = ra[k] - rb[k]; }
        no_ = (int)outs.size(); O_.assign((size_t)no_ * nw, 0.0);
        for (int o = 0; o < no_; ++o) { auto it = c_.names.find(outs[o]); if (it == c_.names.end()) return false; vrow(it->second, ra); for (int k = 0; k < nw; ++k) O_[(size_t)o * nw + k] = ra[k]; }
        R_ = nz_ + m_ + no_; A_.assign((size_t)nw * R_, 0.0); acc_.assign(R_, 0.0);
        if (m_ > 4 || np > 2) return false;
        for (int q = 0; q < m_; ++q) for (int k = 0; k < np; ++k) Dm_[q][k] = C_[(size_t)q * nw + nu + k];
        for (int k = 0; k < nw; ++k) {
            for (int i = 0; i < nz_; ++i) A_[(size_t)k * R_ + i] = W_[(size_t)i * nw + k];
            for (int q = 0; q < m_; ++q) A_[(size_t)k * R_ + nz_ + q] = (k < nu) ? C_[(size_t)q * nw + k] : 0.0;   // controls: inputs and states only
            for (int o = 0; o < no_; ++o) A_[(size_t)k * R_ + nz_ + m_ + o] = O_[(size_t)o * nw + k];
        }
        nw_ = nw; z_.assign(nz_, 0.0); zn_.assign(nz_, 0.0); w_.assign(nw, 0.0); y_.assign(no_, 0.0); v_.assign(m_, 0.0); vp_.assign(m_, 0.0); cur_.assign(np, 0.0);
        return true;
    }
    // u: ni_ input values; returns after updating the state; read outputs with out(k).
    // All rows (states, controls, outputs) in one column-major matrix: each column adds an independent multiply-add per row (vectorises without
    // reassociating sums). Controls first from the inputs and states, then the port currents' columns complete the states and outputs.
    void process(const double* u) {
        const int R = R_, nu = ni_ + nz_; double* __restrict acc = acc_.data(); const double* __restrict A = A_.data();
        for (int i = 0; i < R; ++i) acc[i] = A[i] * u[0];
        for (int k = 1; k < ni_; ++k) { const double x = u[k]; const double* __restrict c = A + (size_t)k * R; for (int i = 0; i < R; ++i) acc[i] += c[i] * x; }
        for (int k = 0; k < nz_; ++k) { const double x = z_[k]; const double* __restrict c = A + (size_t)(ni_ + k) * R; for (int i = 0; i < R; ++i) acc[i] += c[i] * x; }
        solve(acc + nz_);
        for (int k = 0; k < np_; ++k) { const double x = cur_[k]; const double* __restrict c = A + (size_t)(nu + k) * R; for (int i = 0; i < R; ++i) acc[i] += c[i] * x; }
        for (int i = 0; i < nz_; ++i) z_[i] = acc[i];
        for (int o = 0; o < no_; ++o) y_[o] = acc[nz_ + m_ + o];
        ++samples_;
    }
    double out(int k) const { return y_[k]; }
    double current(int k) const { return cur_[k]; }
    double control(int q) const { return v_[q]; }
    int states() const { return nz_; }
    int inputs() const { return ni_; }
    double meanIters() const { return samples_ ? double(iters_) / samples_ : 0; }
    long fails() const { return fails_; }
    void reset() { std::fill(z_.begin(), z_.end(), 0.0); std::fill(v_.begin(), v_.end(), 0.0); std::fill(vp_.begin(), vp_.end(), 0.0); }
    void adoptState(const NLEngine& o) { if (o.nz_ == nz_ && o.m_ == m_) { z_ = o.z_; v_ = o.v_; vp_ = o.vp_; cur_ = o.cur_; } }
    void setTol(double t) { tol_ = t; }
    void setQuadTol(double t) { qtol_ = t; }        // accept a step this small without another evaluation (0 = off)

    // port current and derivatives with respect to its controls (dI/dv0, dI/dv1)
    static double eval(const Port& q, const double* v, double* d) {
        if (q.type == Port::Diode || q.type == Port::Junction) {
            const double is = q.p[0], vl = q.p[2], vt = v[0] + q.v0;
            if (vt < -0.5) { d[0] = 0; const double x = vt * q.inv; return x < -40 ? -q.i0 : -q.i0 + is * dk::fexp(x); }   // reverse (derivative negligible; no denormals)
            if (vt <= vl) { const double e = is * dk::fexp(vt * q.inv); d[0] = e * q.inv; return e - q.i0; }
            const double e = is * dk::fexp(vl * q.inv); d[0] = e * q.inv; return e - q.i0 + d[0] * (vt - vl);
        }
        const double K = q.p[0], vto = q.p[1], u2 = q.p[2];      // u2 = 2 Ut
        auto F = [&](double x, double& dF) {
            const double t = (x - vto) / u2;
            double l, s;                                         // l = ln(1 + e^t), s = logistic(t)
            if (t > 30) { l = t; s = 1.0; } else if (t < -30) { const double e = dk::fexp(t); l = e; s = e; } else { const double e = dk::fexp(t); l = dk::flog1p(e); s = e / (1.0 + e); }
            dF = 2.0 * l * s / u2; return l * l;
        };
        double d0, d1; const double f0 = F(v[0], d0), f1 = F(v[1], d1);
        d[0] = K * d0; d[1] = -K * d1; return K * (f0 - f1);
    }

    // steady state for constant inputs u (capacitors open, inductors shorted, ports solved): sets the states and the Newton start; false if singular
    bool initDC(const double* u) {
        std::vector<double> P; if (!assemble(true, P)) return false;
        const int nn = c_.nn, nl = (int)c_.ls.size(), nc = (int)c_.cs.size(), nd = ni_ + np_;
        auto inCol = [&](int n) { return n <= Circuit::IN ? Circuit::IN - n : -1; };
        auto vrow = [&](int n, std::vector<double>& row) { row.assign(nd, 0.0); if (inCol(n) >= 0) row[inCol(n)] = 1.0; else if (n >= 0) for (int k = 0; k < nd; ++k) row[k] = P[(size_t)n * nd + k]; };
        std::vector<double> ra, rb, Cd((size_t)m_ * nd);
        for (int q = 0; q < m_; ++q) { vrow(ctlA_[q], ra); vrow(ctlB_[q], rb); for (int k = 0; k < nd; ++k) Cd[(size_t)q * nd + k] = ra[k] - rb[k]; }
        double p[4];
        for (int q = 0; q < m_; ++q) { double sum = 0; for (int k = 0; k < ni_; ++k) sum += Cd[(size_t)q * nd + k] * u[k]; p[q] = sum; }
        solveWith(p, [&](int q, int k) { return Cd[(size_t)q * nd + ni_ + k]; }, 200);
        vp_ = v_;                                       // no extrapolation from the DC point
        std::vector<double> x(nd); for (int k = 0; k < ni_; ++k) x[k] = u[k]; for (int k = 0; k < np_; ++k) x[ni_ + k] = cur_[k];
        auto val = [&](int n) { vrow(n, ra); double sum = 0; for (int k = 0; k < nd; ++k) sum += ra[k] * x[k]; return sum; };
        for (int i = 0; i < nc; ++i) { const auto& k = c_.cs[i]; z_[i] = (2.0 * k.c / T_) * (val(k.a) - val(k.b)); }   // steady state: h = g v (g = 2C/T, h_new = 2 g v - h)
        std::vector<double> il(nl); for (int j = 0; j < nl; ++j) { double sum = 0; for (int k = 0; k < nd; ++k) sum += P[(size_t)(nn + j) * nd + k] * x[k]; il[j] = sum; }
        for (int j = 0; j < nl; ++j) { double sum = 0; for (int k = 0; k < nl; ++k) sum += Lm_[(size_t)j * nl + k] * il[k]; z_[nc + j] = 2.0 / T_ * sum; }
        return true;
    }

private:
    Circuit c_; int nz_ = 0, ni_ = 0, np_ = 0, m_ = 0, no_ = 0, nw_ = 0; double T_ = 1.0 / 48000;

    // P = A^-1 B for the transient system (columns: inputs, states, port currents) or the DC system (inputs, port currents)
    bool assemble(bool dc, std::vector<double>& B) {
        const int nn = c_.nn, nl = (int)c_.ls.size(), nc = (int)c_.cs.size(), N = nn + nl, ni = ni_, np = np_;
        const int nz = dc ? 0 : nz_, nu = ni + nz, nw = nu + np; const double T = T_;
        std::vector<double> A((size_t)N * N, 0.0); B.assign((size_t)N * nw, 0.0);
        auto a = [&](int r, int col, double v) { if (r >= 0 && col >= 0) A[(size_t)r * N + col] += v; };
        auto inCol = [&](int n) { return n <= Circuit::IN ? Circuit::IN - n : -1; };
        auto bw = [&](int r, int col, double v) { if (r >= 0 && col >= 0) B[(size_t)r * nw + col] += v; };
        auto stamp = [&](int p, int q, double g) {
            a(p, p, g); a(q, q, g); a(p, q, -g); a(q, p, -g);
            if (inCol(p) >= 0) bw(q, inCol(p), g); if (inCol(q) >= 0) bw(p, inCol(q), g);
        };
        for (int i = 0; i < nn; ++i) a(i, i, 1e-12);
        for (auto& r : c_.rs) stamp(r.a, r.b, r.g);
        if (!dc) for (int i = 0; i < nc; ++i) { const auto& k = c_.cs[i]; const double g = 2.0 * k.c / T; stamp(k.a, k.b, g); bw(k.a, ni + i, 1.0); bw(k.b, ni + i, -1.0); }
        for (auto& g : c_.gs) {
            auto ctl = [&](int row, double s) {
                if (row < 0) return;
                if (g.c >= 0) a(row, g.c, s * g.gm); else if (inCol(g.c) >= 0) bw(row, inCol(g.c), -s * g.gm);
                if (g.d >= 0) a(row, g.d, -s * g.gm); else if (inCol(g.d) >= 0) bw(row, inCol(g.d), s * g.gm);
            };
            ctl(g.a, 1.0); ctl(g.b, -1.0);
        }
        for (int j = 0; j < nl; ++j) {
            const auto& l = c_.ls[j]; const int r = nn + j;
            if (l.a >= 0) { a(r, l.a, 1.0); a(l.a, r, 1.0); } else if (inCol(l.a) >= 0) bw(r, inCol(l.a), -1.0);
            if (l.b >= 0) { a(r, l.b, -1.0); a(l.b, r, -1.0); } else if (inCol(l.b) >= 0) bw(r, inCol(l.b), 1.0);
            if (!dc) { for (int k = 0; k < nl; ++k) a(r, nn + k, -2.0 / T * Lm_[(size_t)j * nl + k]); bw(r, ni + nc + j, -1.0); }
            else a(r, r, -1e-9);                       // DC: an inductor is a (nearly) ideal short
        }
        for (int k = 0; k < np; ++k) for (auto& ij : ports_[k].inj) bw(ij.first, nu + k, ij.second);   // injection pattern (Diode / Ekv: leaves a, enters b)
        for (int col = 0; col < N; ++col) {
            int piv = col; for (int r = col + 1; r < N; ++r) if (std::fabs(A[(size_t)r * N + col]) > std::fabs(A[(size_t)piv * N + col])) piv = r;
            if (std::fabs(A[(size_t)piv * N + col]) < 1e-300) return false;
            if (piv != col) { for (int k = 0; k < N; ++k) std::swap(A[(size_t)col * N + k], A[(size_t)piv * N + k]); for (int k = 0; k < nw; ++k) std::swap(B[(size_t)col * nw + k], B[(size_t)piv * nw + k]); }
            const double d = 1.0 / A[(size_t)col * N + col];
            for (int r = 0; r < N; ++r) {
                if (r == col) continue; const double f = A[(size_t)r * N + col] * d; if (f == 0.0) continue;
                for (int k = col; k < N; ++k) A[(size_t)r * N + k] -= f * A[(size_t)col * N + k];
                for (int k = 0; k < nw; ++k) B[(size_t)r * nw + k] -= f * B[(size_t)col * nw + k];
            }
        }
        for (int r = 0; r < N; ++r) { const double d = 1.0 / A[(size_t)r * N + r]; for (int k = 0; k < nw; ++k) B[(size_t)r * nw + k] *= d; }
        return true;
    }
    std::vector<Port> ports_; std::vector<int> ctlA_, ctlB_;
    std::vector<double> Lm_, W_, C_, O_, A_, acc_, z_, zn_, w_, y_, v_, vp_, cur_; int R_ = 0; double Dm_[4][2] = {};
    double tol_ = 1e-9, qtol_ = 0; long iters_ = 0, samples_ = 0, fails_ = 0;

    // v = p + D f(v), D = C_ columns of the port currents. Newton from a linear extrapolation of the last two solutions; a junction port that the
    // prediction (the last currents) puts clearly in reverse (total voltage below -0.15 V) is frozen at that point's current (re-solved with it live if
    // the result comes out above -0.05 V); the final currents are the last Newton step's linear update (no extra evaluation).
    void solve(const double* p) { const double (*Dm)[2] = Dm_; solveWith(p, [Dm](int q, int k) { return Dm[q][k]; }, 40, true); }
    template <typename DF> void solveWith(const double* p, DF D, int maxIt, bool predict = false) {
        int ofs[2] = {0, 0}; { int q0 = 0; for (int k = 0; k < np_; ++k) { ofs[k] = q0; q0 += ports_[k].type == Port::Ekv ? 2 : 1; } }
        bool off[2] = {false, false}; double vpred[2] = {0, 0};
        if (predict) for (int k = 0; k < np_; ++k) if (ports_[k].type != Port::Ekv) {
            const int q = ofs[k]; double vl = p[q]; for (int j = 0; j < np_; ++j) vl += D(q, j) * cur_[j];
            if (vl + (ports_[k].type == Port::Junction ? ports_[k].p[3] : 0.0) < -0.15) { off[k] = true; vpred[k] = vl; }
        }
        for (int pass = 0; pass < 2; ++pass) {
            double v[4], f[2], dfd[2][2] = {{0, 0}, {0, 0}}, dv[2] = {0, 0}; bool conv = false;
            for (int q = 0; q < m_; ++q) v[q] = v_[q];
            if (predict) for (int k = 0; k < np_; ++k) {
                if (ports_[k].type == Port::Ekv) { for (int j = 0; j < 2; ++j) v[ofs[k] + j] = 2.0 * v_[ofs[k] + j] - vp_[ofs[k] + j]; }
                else if (!off[k]) { const int q = ofs[k]; v[q] += std::min(v_[q] - vp_[q], 2.0 * ports_[k].p[1]); }   // junctions: forward extrapolation capped (an exponential overshoots)
            }
            for (int k = 0; k < np_; ++k) if (off[k]) { const double x = (vpred[k] + ports_[k].v0) * ports_[k].inv; f[k] = -ports_[k].i0 + (x < -40 ? 0.0 : ports_[k].p[0] * dk::fexp(x)); }   // frozen at the predicted (reverse) point: about -IS
            for (int it = 0; it < maxIt; ++it) {
                for (int k = 0; k < np_; ++k) if (!off[k]) { double d[2] = {0, 0}; f[k] = eval(ports_[k], v + ofs[k], d); dfd[k][0] = d[0]; dfd[k][1] = d[1]; }
                double r[2], J[2][2];
                for (int q = 0; q < m_; ++q) {
                    r[q] = p[q] - v[q]; for (int k = 0; k < np_; ++k) r[q] += D(q, k) * f[k];
                    for (int c = 0; c < m_; ++c) J[q][c] = (q == c) ? -1.0 : 0.0;
                    for (int k = 0; k < np_; ++k) if (!off[k]) { const int nck = ports_[k].type == Port::Ekv ? 2 : 1; for (int j = 0; j < nck; ++j) J[q][ofs[k] + j] += D(q, k) * dfd[k][j]; }
                }
                if (m_ == 1) dv[0] = -r[0] / J[0][0];
                else { const double det = J[0][0] * J[1][1] - J[0][1] * J[1][0]; dv[0] = -(r[0] * J[1][1] - r[1] * J[0][1]) / det; dv[1] = -(J[0][0] * r[1] - J[1][0] * r[0]) / det; }
                double mx = 0; bool limited = false;
                for (int k = 0; k < np_; ++k) {
                    const int nck = ports_[k].type == Port::Ekv ? 2 : 1;
                    for (int j = 0; j < nck; ++j) {
                        const int q = ofs[k] + j; double s = dv[q];
                        if (off[k]) { v[q] += s; continue; }            // exact in one step (its current is a constant)
                        if (ports_[k].type != Port::Ekv) {              // junction limit (SPICE pnjlim) on the total junction voltage
                            const double nvt = ports_[k].p[1], vcrit = ports_[k].vcrit;
                            const double v0 = ports_[k].type == Port::Junction ? ports_[k].p[3] : 0.0, vo = v[q] + v0, vn = vo + s;
                            if (vn > vcrit && std::fabs(s) > 2 * nvt) {
                                if (vo > 0) { const double arg = 1 + s / nvt; s = arg > 0 ? nvt * std::log(arg) : vcrit - vo; }
                                else s = nvt * std::log(vn / nvt) - vo;
                                limited = true;
                            }
                        } else if (std::fabs(s) > 0.5) { s = std::copysign(0.5, s); limited = true; }
                        dv[q] = s; v[q] += s; mx = std::max(mx, std::fabs(s));
                    }
                }
                ++iters_;
                if (!limited && (mx < tol_ || mx < qtol_)) { conv = true; break; }   // qtol: Newton's next error is ~ C dv^2 (C ~ 10 / V): below tol
                if (it == maxIt - 1) ++fails_;
            }
            // currents: the last evaluation updated linearly by the last step
            for (int k = 0; k < np_; ++k) {
                if (off[k]) { cur_[k] = f[k]; continue; }
                if (!conv) { double d[2]; cur_[k] = eval(ports_[k], v + ofs[k], d); continue; }
                double c = f[k]; const int nck = ports_[k].type == Port::Ekv ? 2 : 1;
                for (int j = 0; j < nck; ++j) c += dfd[k][j] * dv[ofs[k] + j];
                cur_[k] = c;
            }
            bool redo = false;
            for (int k = 0; k < np_; ++k) if (off[k] && v[ofs[k]] + (ports_[k].type == Port::Junction ? ports_[k].p[3] : 0.0) > -0.05) { off[k] = false; redo = true; }
            if (!redo || pass == 1) { for (int q = 0; q < m_; ++q) { vp_[q] = v_[q]; v_[q] = v[q]; } break; }
        }
    }
};

} // namespace lin
