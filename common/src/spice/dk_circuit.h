// Generic netlist -> DK-method real-time solver.
//
// Linear elements (resistors, capacitors, inductors with mutual coupling) are stamped once into a modified-nodal system with trapezoidal
// companion models, which is inverted at init; every sample then costs one matrix-vector product for the linear part plus a small Newton
// solve on the control voltages (vgk, vpk) of the triodes, whose Koren plate current is the only nonlinearity.
// Same method and device equations as src/ep3_dk.h (checked there against the per-sample netlist solver and ngspice), generalised to any
// number of nodes, inductors and tubes. The tube model is Koren's (normankoren.com): Ip = E1^EX / KG1,
// E1 = Vpk/KP * ln(1 + exp(KP*(1/MU + Vgk/sqrt(KVB + Vpk^2)))); no grid current.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

namespace dk {

constexpr int IN = -1, GND = -2, VDD = -3;       // known nodes: the input source, ground, the supply rail

// A nonlinear current with one or two control voltages (node-pair differences) and an injection pattern over circuit nodes.
//   type 0: Koren triode, controls (vgk, vpk), parameters mu ex kg1 kp kvb; the current flows plate -> cathode.
//   type 1: exponential junction, one control v: I = IS (exp(v / (N Vt)) - 1), continued linearly above 0.9 V; parameters IS and N*Vt.
// A bipolar transistor is two type-1 elements (forward vbe, reverse vbc): the Ebers-Moll currents with beta_F and beta_R.
struct NlElem {
    int type = 0, nctl = 0; int ca[2] = {GND, GND}, cb[2] = {GND, GND}; double p[8] = {0, 0, 0, 0, 0, 0, 0, 0}; double v0[2] = {0, 0}, lim[2] = {20.0, 20.0};
    std::vector<std::pair<int, double>> inj;     // current injected into each node per unit of the element's current
};

struct Circuit {
    std::map<std::string, int> names; int nn = 0;
    struct R_ { int a, b; double r; };
    struct C_ { int a, b; double c; };
    struct L_ { int a, b; double l; };
    struct K_ { int j1, j2; double k; };
    std::vector<R_> rs; std::vector<C_> cs; std::vector<L_> ls; std::vector<K_> ks; std::vector<NlElem> nls;
    std::map<std::string, int> lnames;

    int node(const std::string& s) {
        if (s == "0" || s == "gnd") return GND;
        if (s == "in") return IN;
        if (s == "vdd") return VDD;
        auto it = names.find(s); if (it != names.end()) return it->second;
        names[s] = nn; return nn++;
    }
    void R(const std::string& a, const std::string& b, double r) { rs.push_back({node(a), node(b), std::max(r, 1e-3)}); }
    void C(const std::string& a, const std::string& b, double c) { cs.push_back({node(a), node(b), c}); }
    void L(const std::string& name, const std::string& a, const std::string& b, double l) { lnames[name] = (int)ls.size(); ls.push_back({node(a), node(b), l}); }
    void K(const std::string& l1, const std::string& l2, double k) { ks.push_back({lnames.at(l1), lnames.at(l2), k}); }
    void T(const std::string& p, const std::string& g, const std::string& k, double mu, double ex, double kg1, double kp, double kvb) {
        NlElem e; e.type = 0; e.nctl = 2; int P = node(p), G = node(g), Kn = node(k);
        e.ca[0] = G; e.cb[0] = Kn; e.ca[1] = P; e.cb[1] = Kn; e.p[0] = mu; e.p[1] = ex; e.p[2] = kg1; e.p[3] = kp; e.p[4] = kvb; e.v0[0] = -1.0; e.v0[1] = 100.0;
        e.inj = {{P, -1.0}, {Kn, 1.0}}; nls.push_back(e);
    }
    // diode, anode a -> cathode k: I = IS (exp(v / (N Vt)) - 1), the same junction element as a transistor's (no series resistance, no charge)
    void D(const std::string& a, const std::string& k, double is, double n = 1.0) {
        const double vt = 0.025852; int A = node(a), K = node(k);
        NlElem d; d.type = 1; d.nctl = 1; d.ca[0] = A; d.cb[0] = K; d.p[0] = is; d.p[1] = n * vt; d.v0[0] = 0.0; d.lim[0] = 0.12;
        d.inj = {{A, -1.0}, {K, 1.0}}; nls.push_back(d);
    }
    // anti-parallel diode pair between a and b (one control voltage): I = IS (exp(v / (N Vt)) - exp(-v / (N Vt))); its DC point must be 0 V
    void Dpair(const std::string& a, const std::string& b, double is, double n = 1.0) {
        const double vt = 0.025852; int A = node(a), B = node(b);
        NlElem d; d.type = 3; d.nctl = 1; d.ca[0] = A; d.cb[0] = B; d.p[0] = is; d.p[1] = n * vt; d.v0[0] = 0.0; d.lim[0] = 0.12;
        d.inj = {{A, -1.0}, {B, 1.0}}; nls.push_back(d);
    }
    // NPN transistor, Ebers-Moll (no Early effect, no junction charge: add those capacitors as ordinary C elements)
    // reverse = false leaves the reverse (collector-base) junction out: for a transistor whose collector is always far above its base, half the nonlinear currents
    void Q(const std::string& c, const std::string& b, const std::string& e, double is, double bf, double br = 1.0, double nf = 1.0, double nr = 1.0, bool reverse = true) {
        const double vt = 0.025852; int C = node(c), B = node(b), E = node(e);
        NlElem f; f.type = 1; f.nctl = 1; f.ca[0] = B; f.cb[0] = E; f.p[0] = is; f.p[1] = nf * vt; f.v0[0] = 0.55; f.lim[0] = 0.12;
        f.inj = {{C, -1.0}, {B, -1.0 / bf}, {E, 1.0 + 1.0 / bf}}; nls.push_back(f);
        if (!reverse) return;
        NlElem r; r.type = 1; r.nctl = 1; r.ca[0] = B; r.cb[0] = C; r.p[0] = is; r.p[1] = nr * vt; r.v0[0] = -2.0; r.lim[0] = 0.12;
        r.inj = {{C, 1.0 + 1.0 / br}, {B, -1.0 / br}, {E, -1.0}}; nls.push_back(r);
    }
};

template <typename T> class FastEngineT;

class Engine {
    template <typename T> friend class FastEngineT;
public:
    // fs: sample rate of the solver; vdd: supply rail voltage. Throws nothing; check ok().
    void init(const Circuit& c, double fs, double vdd) {
        c_ = c; T_ = 1.0 / fs; vdd_ = vdd;
        nn_ = c_.nn; nl_ = (int)c_.ls.size(); nt_ = (int)c_.nls.size(); ncap_ = (int)c_.cs.size();
        N_ = nn_ + nl_; nu_ = 2 + ncap_ + nl_; m_ = 0; ofs_.assign(nt_, 0);
        for (int t = 0; t < nt_; ++t) { ofs_[t] = m_; m_ += c_.nls[t].nctl; }
        // inductance matrix
        Lm_.assign(nl_ * nl_, 0.0);
        for (int j = 0; j < nl_; ++j) Lm_[j * nl_ + j] = c_.ls[j].l;
        for (auto& k : c_.ks) { double v = k.k * std::sqrt(c_.ls[k.j1].l * c_.ls[k.j2].l); Lm_[k.j1 * nl_ + k.j2] = v; Lm_[k.j2 * nl_ + k.j1] = v; }
        // DC operating point (capacitors open, inductors short), then the transient system
        build(true); solveDC();
        build(false);
        capv_.assign(ncap_, 0.0); capi_.assign(ncap_, 0.0);
        for (int i = 0; i < ncap_; ++i) capv_[i] = kv(xdc_, c_.cs[i].a, 0.0) - kv(xdc_, c_.cs[i].b, 0.0);
        indi_.assign(nl_, 0.0); indv_.assign(nl_, 0.0);
        for (int j = 0; j < nl_; ++j) indi_[j] = xdc_[nn_ + j];
        vc_ = vcdc_; x_ = xdc_; iters_ = 0; samples_ = 0; fails_ = 0;
    }
    void process(double vin) {
        std::vector<double>& u = u_;
        u[0] = vin; u[1] = vdd_;
        for (int i = 0; i < ncap_; ++i) u[2 + i] = geq_[i] * capv_[i] + capi_[i];
        for (int j = 0; j < nl_; ++j) { double s = 0; for (int k = 0; k < nl_; ++k) s += Lm_[j * nl_ + k] * indi_[k]; u[2 + ncap_ + j] = -(2.0 / T_) * s - indv_[j]; }
        for (int r = 0; r < N_; ++r) { double s = 0; for (int q = hrow_[r]; q < hrow_[r + 1]; ++q) s += hval_[q] * u[hcol_[q]]; xl_[r] = s; }
        newton(xl_, vc_, cur_);
        for (int r = 0; r < N_; ++r) { double s = xl_[r]; for (int j = 0; j < nt_; ++j) s += Z_[(size_t)r * nt_ + j] * cur_[j]; x_[r] = s; }
        for (int i = 0; i < ncap_; ++i) {
            double v = kv(x_, c_.cs[i].a, vin) - kv(x_, c_.cs[i].b, vin), hist = geq_[i] * capv_[i] + capi_[i];
            capi_[i] = geq_[i] * v - hist; capv_[i] = v;
        }
        for (int j = 0; j < nl_; ++j) { indv_[j] = kv(x_, c_.ls[j].a, vin) - kv(x_, c_.ls[j].b, vin); indi_[j] = x_[nn_ + j]; }
    }
    int index(const std::string& name) const { auto it = c_.names.find(name); return it == c_.names.end() ? -1 : it->second; }
    double value(int idx) const { return x_[idx]; }
    double node(const std::string& name) const { auto it = c_.names.find(name); return it == c_.names.end() ? 0.0 : x_[it->second]; }
    double dcNode(const std::string& name) const { auto it = c_.names.find(name); return it == c_.names.end() ? 0.0 : xdc_[it->second]; }
    double meanIters() const { return samples_ ? double(iters_) / samples_ : 0; }
    long fails() const { return fails_; }
    int size() const { return N_; }
    int hNonzeros() const { return (int)hval_.size(); }
    int hInputs() const { return nu_; }
    const std::vector<double>& controls() const { return vc_; }   // current control voltages (absolute), for diagnostics
    int tubes() const { return nt_; }          // number of nonlinear currents (tubes, and two per transistor)

private:
    Circuit c_; double T_ = 0, vdd_ = 0; int nn_ = 0, nl_ = 0, nt_ = 0, ncap_ = 0, N_ = 0, nu_ = 0, m_ = 0;
    std::vector<int> hrow_, hcol_, ofs_; std::vector<double> hval_;
    std::vector<double> vl_, gm_, gp_, f_, J_;
    std::vector<double> Lm_, H_, Z_, Kc_, geq_, xdc_, x_, xl_, u_, vc_, vcdc_, cur_, capv_, capi_, indi_, indv_;
    long iters_ = 0, samples_ = 0, fails_ = 0;

    double kv(const std::vector<double>& x, int n, double vin) const { return n >= 0 ? x[n] : (n == IN ? vin : n == VDD ? vdd_ : 0.0); }
    int col(int known) const { return known == IN ? 0 : known == VDD ? 1 : -1; }

    static bool invert(std::vector<double>& A, int n) {          // Gauss-Jordan, in place
        std::vector<double> M((size_t)n * 2 * n, 0.0);
        for (int i = 0; i < n; ++i) { for (int j = 0; j < n; ++j) M[(size_t)i * 2 * n + j] = A[(size_t)i * n + j]; M[(size_t)i * 2 * n + n + i] = 1.0; }
        for (int c = 0; c < n; ++c) {
            int p = c; for (int r = c + 1; r < n; ++r) if (std::fabs(M[(size_t)r * 2 * n + c]) > std::fabs(M[(size_t)p * 2 * n + c])) p = r;
            if (std::fabs(M[(size_t)p * 2 * n + c]) < 1e-300) return false;
            if (p != c) for (int j = 0; j < 2 * n; ++j) std::swap(M[(size_t)c * 2 * n + j], M[(size_t)p * 2 * n + j]);
            double d = M[(size_t)c * 2 * n + c]; for (int j = 0; j < 2 * n; ++j) M[(size_t)c * 2 * n + j] /= d;
            for (int r = 0; r < n; ++r) if (r != c) { double f = M[(size_t)r * 2 * n + c]; if (f != 0) for (int j = 0; j < 2 * n; ++j) M[(size_t)r * 2 * n + j] -= f * M[(size_t)c * 2 * n + j]; }
        }
        for (int i = 0; i < n; ++i) for (int j = 0; j < n; ++j) A[(size_t)i * n + j] = M[(size_t)i * 2 * n + n + j];
        return true;
    }

    void build(bool dc) {
        std::vector<double> A((size_t)N_ * N_, 0.0), B((size_t)N_ * nu_, 0.0), C((size_t)N_ * std::max(nt_, 1), 0.0);
        auto a = [&](int r, int cc) -> double& { return A[(size_t)r * N_ + cc]; };
        auto b = [&](int r, int cc) -> double& { return B[(size_t)r * nu_ + cc]; };
        const double gmin = dc ? 1e-11 : 1e-12;
        for (int i = 0; i < nn_; ++i) a(i, i) += gmin;
        auto G = [&](int p, int q, double g) {
            if (p >= 0) { a(p, p) += g; if (q >= 0) a(p, q) -= g; else if (col(q) >= 0) b(p, col(q)) += g; }
            if (q >= 0) { a(q, q) += g; if (p >= 0) a(q, p) -= g; else if (col(p) >= 0) b(q, col(p)) += g; }
        };
        for (auto& r : c_.rs) G(r.a, r.b, 1.0 / r.r);
        geq_.assign(ncap_, 0.0);
        if (!dc) for (int i = 0; i < ncap_; ++i) {
            auto& cc = c_.cs[i]; geq_[i] = 2.0 * cc.c / T_; G(cc.a, cc.b, geq_[i]);
            if (cc.a >= 0) b(cc.a, 2 + i) += 1.0;
            if (cc.b >= 0) b(cc.b, 2 + i) -= 1.0;
        }
        for (int j = 0; j < nl_; ++j) {
            auto& l = c_.ls[j]; int row = nn_ + j;
            if (l.a >= 0) { a(l.a, row) += 1.0; a(row, l.a) += 1.0; } else if (col(l.a) >= 0) b(row, col(l.a)) -= 1.0;
            if (l.b >= 0) { a(l.b, row) -= 1.0; a(row, l.b) -= 1.0; } else if (col(l.b) >= 0) b(row, col(l.b)) += 1.0;
            if (!dc) { for (int k = 0; k < nl_; ++k) a(row, nn_ + k) -= (2.0 / T_) * Lm_[j * nl_ + k]; b(row, 2 + ncap_ + j) += 1.0; }
        }
        for (int t = 0; t < nt_; ++t) for (auto& ij : c_.nls[t].inj) if (ij.first >= 0) C[(size_t)ij.first * nt_ + t] += ij.second;
        if (!invert(A, N_)) { std::fprintf(stderr, "dk: singular system\n"); }
        H_.assign((size_t)N_ * nu_, 0.0); Z_.assign((size_t)N_ * std::max(nt_, 1), 0.0);
        for (int r = 0; r < N_; ++r) for (int k = 0; k < N_; ++k) {
            double v = A[(size_t)r * N_ + k]; if (v == 0) continue;
            for (int j = 0; j < nu_; ++j) H_[(size_t)r * nu_ + j] += v * B[(size_t)k * nu_ + j];
            for (int j = 0; j < nt_; ++j) Z_[(size_t)r * nt_ + j] += v * C[(size_t)k * nt_ + j];
        }
        Kc_.assign((size_t)m_ * std::max(nt_, 1), 0.0);
        auto zr = [&](int n, int j) { return n >= 0 ? Z_[(size_t)n * nt_ + j] : 0.0; };
        for (int t = 0; t < nt_; ++t) for (int q = 0; q < c_.nls[t].nctl; ++q) for (int j = 0; j < nt_; ++j)
            Kc_[(size_t)(ofs_[t] + q) * nt_ + j] = zr(c_.nls[t].ca[q], j) - zr(c_.nls[t].cb[q], j);
        xl_.assign(N_, 0.0); x_.assign(N_, 0.0); cur_.assign(std::max(nt_, 1), 0.0); u_.assign(nu_, 0.0);
        vl_.assign(m_, 0.0); gm_.assign(2 * std::max(nt_, 1), 0.0); gp_.assign(std::max(nt_, 1), 0.0); f_.assign(m_, 0.0); J_.assign((size_t)m_ * m_, 0.0);
        hrow_.assign(N_ + 1, 0); hcol_.clear(); hval_.clear();
        for (int r = 0; r < N_; ++r) { for (int j = 0; j < nu_; ++j) { double v = H_[(size_t)r * nu_ + j]; if (std::fabs(v) > 1e-13) { hcol_.push_back(j); hval_.push_back(v); } } hrow_[r + 1] = (int)hcol_.size(); }
        if (vc_.size() != (size_t)m_) vc_.assign(m_, 0.0);
    }

    // current and its derivatives with respect to the element's control voltages
    void eval(const NlElem& e, const double* vc, double& i, double* d) const {
        if (e.type == 3) {   // anti-parallel pair, continued linearly beyond +-0.9 V
            const double vmax = 0.9, nvt = e.p[1], v = vc[0], a = std::fabs(v);
            if (a > vmax) { const double ep = std::exp(vmax / nvt), em = 1.0 / ep, g = e.p[0] / nvt * (ep + em); i = std::copysign(e.p[0] * (ep - em) + g * (a - vmax), v); d[0] = g; }
            else { const double ep = std::exp(v / nvt), em = 1.0 / ep; i = e.p[0] * (ep - em); d[0] = e.p[0] / nvt * (ep + em); }
            return;
        }
        if (e.type == 1) {
            const double vmax = 0.9, nvt = e.p[1]; double v = vc[0];
            if (v > vmax) { double ex = std::exp(vmax / nvt), g = e.p[0] / nvt * ex; i = e.p[0] * (ex - 1) + g * (v - vmax); d[0] = g; }
            else { double ex = std::exp(v / nvt); i = e.p[0] * (ex - 1); d[0] = e.p[0] / nvt * ex; }
            return;
        }
        const double mu = e.p[0], exn = e.p[1], kg1 = e.p[2], kp = e.p[3], kvb = e.p[4], vgk = vc[0], vpk = vc[1];
        double s = std::sqrt(kvb + vpk * vpk), arg = kp * (1.0 / mu + vgk / s), sp, sig;
        if (arg > 30) { sp = arg; sig = 1.0; } else if (arg < -30) { sp = std::exp(arg); sig = sp; } else { double ee = std::exp(arg); sp = std::log1p(ee); sig = ee / (1.0 + ee); }
        double e1 = vpk / kp * sp;
        if (e1 <= 1e-9) { i = 0; d[0] = d[1] = 0; return; }
        double pw = std::pow(e1, exn);
        i = pw / kg1;
        double dI = exn * pw / e1 / kg1;
        d[0] = dI * vpk * sig / s;
        d[1] = dI * (sp / kp - vpk * vpk * vgk * sig / (s * s * s));
    }

    bool newton(const std::vector<double>& xl, std::vector<double>& vc, std::vector<double>& cur) {
        if (nt_ == 0) return true;
        std::vector<double>& vl = vl_; std::vector<double>& f = f_; std::vector<double>& J = J_; std::vector<double>& dd = gm_;   // dd: derivatives, 2 per element
        for (int t = 0; t < nt_; ++t) for (int q = 0; q < c_.nls[t].nctl; ++q) { auto& e = c_.nls[t]; vl[ofs_[t] + q] = (e.ca[q] >= 0 ? xl[e.ca[q]] : 0.0) - (e.cb[q] >= 0 ? xl[e.cb[q]] : 0.0); }   // a control may be referenced to ground
        int it = 0; bool ok = false;
        for (; it < 60; ++it) {
            for (int t = 0; t < nt_; ++t) eval(c_.nls[t], &vc[ofs_[t]], cur[t], &dd[2 * t]);
            for (int r = 0; r < m_; ++r) {
                double s = vc[r] - vl[r]; for (int j = 0; j < nt_; ++j) s -= Kc_[(size_t)r * nt_ + j] * cur[j]; f[r] = s;
                for (int q = 0; q < m_; ++q) J[(size_t)r * m_ + q] = (r == q) ? 1.0 : 0.0;
                for (int j = 0; j < nt_; ++j) for (int q = 0; q < c_.nls[j].nctl; ++q) J[(size_t)r * m_ + ofs_[j] + q] -= Kc_[(size_t)r * nt_ + j] * dd[2 * j + q];
            }
            for (int c = 0; c < m_; ++c) {
                int p = c; for (int r = c + 1; r < m_; ++r) if (std::fabs(J[(size_t)r * m_ + c]) > std::fabs(J[(size_t)p * m_ + c])) p = r;
                if (p != c) { for (int q = 0; q < m_; ++q) std::swap(J[(size_t)c * m_ + q], J[(size_t)p * m_ + q]); std::swap(f[c], f[p]); }
                for (int r = c + 1; r < m_; ++r) { double fac = J[(size_t)r * m_ + c] / J[(size_t)c * m_ + c]; for (int q = c; q < m_; ++q) J[(size_t)r * m_ + q] -= fac * J[(size_t)c * m_ + q]; f[r] -= fac * f[c]; }
            }
            double dmax = 0;
            for (int r = m_ - 1; r >= 0; --r) { double s = f[r]; for (int q = r + 1; q < m_; ++q) s -= J[(size_t)r * m_ + q] * f[q]; f[r] = s / J[(size_t)r * m_ + r]; }
            double damp = it > 30 ? 0.5 : 1.0;
            for (int t = 0; t < nt_; ++t) for (int q = 0; q < c_.nls[t].nctl; ++q) { int r = ofs_[t] + q; double lim = c_.nls[t].lim[q]; double d = std::clamp(f[r] * damp, -lim, lim); vc[r] -= d; dmax = std::max(dmax, std::fabs(d)); }
            if (dmax < 1e-9) { ok = true; break; }
        }
        for (int t = 0; t < nt_; ++t) eval(c_.nls[t], &vc[ofs_[t]], cur[t], &dd[2 * t]);
        iters_ += it + 1; ++samples_; if (!ok) ++fails_;
        return ok;
    }

    void solveDC() {
        std::vector<double> u(nu_, 0.0); u[1] = vdd_;
        std::vector<double> xl(N_, 0.0), cur(std::max(nt_, 1), 0.0);
        for (int r = 0; r < N_; ++r) { double s = 0; for (int j = 0; j < nu_; ++j) s += H_[(size_t)r * nu_ + j] * u[j]; xl[r] = s; }
        vc_.assign(m_, 0.0); for (int t = 0; t < nt_; ++t) for (int q = 0; q < c_.nls[t].nctl; ++q) vc_[ofs_[t] + q] = c_.nls[t].v0[q];
        bool ok = false;
        for (int rep = 0; rep < 20 && !ok; ++rep) ok = newton(xl, vc_, cur);   // restarts continue from the last iterate
        if (!ok) std::fprintf(stderr, "dk: DC solve did not converge\n");
        xdc_.assign(N_, 0.0);
        for (int r = 0; r < N_; ++r) { double s = xl[r]; for (int j = 0; j < nt_; ++j) s += Z_[(size_t)r * nt_ + j] * cur[j]; xdc_[r] = s; }
        vcdc_ = vc_; iters_ = 0; samples_ = 0; fails_ = 0;
    }
};

} // namespace dk
