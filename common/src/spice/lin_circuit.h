// Linear circuit -> discrete state update, for the parts of a circuit that stay linear (EQ networks around amplifiers that are linearised at their
// operating point). Modified nodal analysis with trapezoidal companion models: capacitors (history current), inductors with mutual coupling (branch
// currents), resistors, voltage-controlled current sources (a linearised transistor = r_pi + g_m source + r_o), one ideal input voltage at node "in".
//
// build() eliminates everything that is not a reactive state, so a sample costs one (nz x (1+nz)) matrix-vector product, nz = caps + inductors:
//   z[n] = F [u[n]; z[n-1]],   y[n] = g [u[n]; z[n-1]]   (y = any node voltage chosen with output()).
// Rebuild on a control change (dense LU, O(N^3), N = nodes + inductors) off the audio thread.
#pragma once
#include <cmath>
#include <map>
#include <string>
#include <vector>

namespace lin {

struct Circuit {
    static constexpr int GND = -1, IN = -2;
    std::map<std::string, int> names; int nn = 0;
    struct R_ { int a, b; double g; };
    struct C_ { int a, b; double c; };
    struct L_ { int a, b; double l; };
    struct K_ { int j1, j2; double k; };
    struct G_ { int a, b, c, d; double gm; };          // current gm (v_c - v_d) leaves node a, enters node b
    std::vector<R_> rs; std::vector<C_> cs; std::vector<L_> ls; std::vector<K_> ks; std::vector<G_> gs;
    std::map<std::string, int> lnames;
    std::vector<std::string> inputs;                    // further ideal voltage inputs (lin::NLEngine only): input k is node IN - 1 - k
    void input(const std::string& name) { inputs.push_back(name); }

    int node(const std::string& s) {
        if (s == "0" || s == "gnd") return GND;
        if (s == "in") return IN;
        for (size_t k = 0; k < inputs.size(); ++k) if (inputs[k] == s) return IN - 1 - (int)k;
        auto it = names.find(s); if (it != names.end()) return it->second;
        names[s] = nn; return nn++;
    }
    void R(const std::string& a, const std::string& b, double r) { rs.push_back({node(a), node(b), 1.0 / std::max(r, 1e-6)}); }
    void C(const std::string& a, const std::string& b, double c) { cs.push_back({node(a), node(b), c}); }
    void L(const std::string& name, const std::string& a, const std::string& b, double l) { lnames[name] = (int)ls.size(); ls.push_back({node(a), node(b), l}); }
    void K(const std::string& l1, const std::string& l2, double k) { ks.push_back({lnames.at(l1), lnames.at(l2), k}); }
    void G(const std::string& a, const std::string& b, const std::string& c, const std::string& d, double gm) { gs.push_back({node(a), node(b), node(c), node(d), gm}); }
    // NPN linearised at its operating point: collector current ic (A), beta, Early voltage (0 = no r_o)
    void Q(const std::string& c, const std::string& b, const std::string& e, double ic, double beta, double vaf = 0.0) {
        const double gm = ic / 0.025852; R(b, e, beta / gm); G(c, e, b, e, gm); if (vaf > 0) R(c, e, vaf / ic);
    }
    // NPN from a simulator's small-signal parameters at the operating point (gm, g_pi, g_o, C_pi, C_mu), e.g. ngspice @q[gm] [gpi] [go] [cpi] [cmu]
    void Qss(const std::string& c, const std::string& b, const std::string& e, double gm, double gpi, double go, double cpi, double cmu) {
        R(b, e, 1.0 / gpi); G(c, e, b, e, gm); if (go > 0) R(c, e, 1.0 / go); if (cpi > 0) C(b, e, cpi); if (cmu > 0) C(b, c, cmu);
    }
};

class Engine {
public:
    // output node name; returns false if the node does not exist
    bool build(Circuit c, double fs, const std::string& out) {
        c_ = std::move(c); const double T = 1.0 / fs;
        const int nn = c_.nn, nl = (int)c_.ls.size(), nc = (int)c_.cs.size(), N = nn + nl;
        nz_ = nc + nl; const int nu = 1 + nz_;
        auto it = c_.names.find(out); if (it == c_.names.end()) return false; const int on = it->second;
        std::vector<double> A((size_t)N * N, 0.0), B((size_t)N * nu, 0.0);
        auto a = [&](int r, int col, double v) { if (r >= 0 && col >= 0) A[(size_t)r * N + col] += v; };
        auto bu = [&](int r, double v) { if (r >= 0) B[(size_t)r * nu] += v; };          // column 0: the input voltage
        auto bz = [&](int r, int k, double v) { if (r >= 0) B[(size_t)r * nu + 1 + k] += v; };
        auto stamp = [&](int p, int q, double g) {                                          // conductance between p and q, "in" known
            a(p, p, g); a(q, q, g); a(p, q, -g); a(q, p, -g);
            if (p == Circuit::IN) bu(q, g); if (q == Circuit::IN) bu(p, g);
        };
        for (auto& r : c_.rs) stamp(r.a, r.b, r.g);
        for (int i = 0; i < nc; ++i) { const auto& k = c_.cs[i]; const double g = 2.0 * k.c / T; stamp(k.a, k.b, g); bz(k.a, i, 1.0); bz(k.b, i, -1.0); }
        for (auto& g : c_.gs) {
            auto ctl = [&](int row, double s) {   // s * gm * (v_c - v_d) on the left side of row
                if (row < 0) return;
                if (g.c >= 0) a(row, g.c, s * g.gm); else if (g.c == Circuit::IN) bu(row, -s * g.gm);
                if (g.d >= 0) a(row, g.d, -s * g.gm); else if (g.d == Circuit::IN) bu(row, s * g.gm);
            };
            ctl(g.a, 1.0); ctl(g.b, -1.0);
        }
        // inductor branches: rows nn + j:  v_a - v_b - (2/T) sum_k L_jk i_k = -(2/T) sum_k L_jk i_k[n-1] - v_j[n-1]; KCL: i_j leaves a, enters b
        Lm_.assign((size_t)nl * nl, 0.0);
        for (int j = 0; j < nl; ++j) Lm_[(size_t)j * nl + j] = c_.ls[j].l;
        for (auto& k : c_.ks) { const double v = k.k * std::sqrt(c_.ls[k.j1].l * c_.ls[k.j2].l); Lm_[(size_t)k.j1 * nl + k.j2] = v; Lm_[(size_t)k.j2 * nl + k.j1] = v; }
        for (int j = 0; j < nl; ++j) {
            const auto& l = c_.ls[j]; const int r = nn + j;
            if (l.a >= 0) { a(r, l.a, 1.0); a(l.a, r, 1.0); } else if (l.a == Circuit::IN) bu(r, -1.0);
            if (l.b >= 0) { a(r, l.b, -1.0); a(l.b, r, -1.0); } else if (l.b == Circuit::IN) bu(r, 1.0);
            for (int k = 0; k < nl; ++k) a(r, nn + k, -2.0 / T * Lm_[(size_t)j * nl + k]);
            bz(r, nc + j, -1.0);                      // h_j = (2/T) sum_k L_jk i_k[n-1] + v_j[n-1]
        }
        // P = A^-1 B (N x nu), Gaussian elimination with partial pivoting
        for (int col = 0; col < N; ++col) {
            int piv = col; for (int r = col + 1; r < N; ++r) if (std::fabs(A[(size_t)r * N + col]) > std::fabs(A[(size_t)piv * N + col])) piv = r;
            if (std::fabs(A[(size_t)piv * N + col]) < 1e-300) return false;
            if (piv != col) { for (int k = 0; k < N; ++k) std::swap(A[(size_t)col * N + k], A[(size_t)piv * N + k]); for (int k = 0; k < nu; ++k) std::swap(B[(size_t)col * nu + k], B[(size_t)piv * nu + k]); }
            const double d = 1.0 / A[(size_t)col * N + col];
            for (int r = 0; r < N; ++r) {
                if (r == col) continue; const double f = A[(size_t)r * N + col] * d; if (f == 0.0) continue;
                for (int k = col; k < N; ++k) A[(size_t)r * N + k] -= f * A[(size_t)col * N + k];
                for (int k = 0; k < nu; ++k) B[(size_t)r * nu + k] -= f * B[(size_t)col * nu + k];
            }
        }
        for (int r = 0; r < N; ++r) { const double d = 1.0 / A[(size_t)r * N + r]; for (int k = 0; k < nu; ++k) B[(size_t)r * nu + k] *= d; }
        // node voltage row of P (input "in" = [1 0 ...], ground = 0)
        auto vrow = [&](int n, std::vector<double>& row) { row.assign(nu, 0.0); if (n == Circuit::IN) row[0] = 1.0; else if (n >= 0) for (int k = 0; k < nu; ++k) row[k] = B[(size_t)n * nu + k]; };
        F_.assign((size_t)nz_ * nu, 0.0); std::vector<double> ra, rb;
        for (int i = 0; i < nc; ++i) {            // h_new = 2 g_c v_new - h_old
            const auto& k = c_.cs[i]; const double g = 2.0 * k.c / T; vrow(k.a, ra); vrow(k.b, rb);
            for (int q = 0; q < nu; ++q) F_[(size_t)i * nu + q] = 2.0 * g * (ra[q] - rb[q]);
            F_[(size_t)i * nu + 1 + i] -= 1.0;
        }
        for (int j = 0; j < nl; ++j) {            // h_new = (2/T) sum_k L_jk i_k,new + v_j,new
            const auto& l = c_.ls[j]; vrow(l.a, ra); vrow(l.b, rb);
            for (int q = 0; q < nu; ++q) {
                double v = ra[q] - rb[q];
                for (int k = 0; k < nl; ++k) v += 2.0 / T * Lm_[(size_t)j * nl + k] * B[(size_t)(nn + k) * nu + q];
                F_[(size_t)(nc + j) * nu + q] = v;
            }
        }
        vrow(on, g_);
        Ftf_.assign((size_t)nu * nz_, 0.0f);               // column-major single-precision copy of F for process()
        for (int i = 0; i < nz_; ++i) for (int q = 0; q < nu; ++q) Ftf_[(size_t)q * nz_ + i] = (float)F_[(size_t)i * nu + q];
        gf_.assign(nu, 0.0f); for (int q = 0; q < nu; ++q) gf_[q] = (float)g_[q];
        zf_.assign(nz_, 0.0f); znf_.assign(nz_, 0.0f);
        return true;
    }
    // z_new = F [u; z] computed column by column (an independent multiply-add per state: vectorises without reassociating sums), single precision
    // (built in double; the float state update was checked against the double one in tests/n1073_eq_check.cpp)
    double process(double u) {
        const float uf = (float)u; float y = gf_[0] * uf;
        for (int k = 0; k < nz_; ++k) y += gf_[1 + k] * zf_[k];
        float* __restrict zn = znf_.data(); const float* __restrict col = Ftf_.data();
        for (int i = 0; i < nz_; ++i) zn[i] = col[i] * uf;
        for (int k = 0; k < nz_; ++k) { const float zk = zf_[k]; const float* __restrict c = col + (size_t)(1 + k) * nz_; for (int i = 0; i < nz_; ++i) zn[i] += c[i] * zk; }
        zf_.swap(znf_);
        return y;
    }
    void reset() { std::fill(zf_.begin(), zf_.end(), 0.0f); }
    int states() const { return nz_; }
    // carry the state of another engine built from the same topology (a control change): keeps the reactive energy, no click
    void adoptState(const Engine& o) { if (o.nz_ == nz_) zf_ = o.zf_; }

private:
    Circuit c_; int nz_ = 0; std::vector<double> F_, g_, Lm_; std::vector<float> Ftf_, gf_, zf_, znf_;
};

} // namespace lin
