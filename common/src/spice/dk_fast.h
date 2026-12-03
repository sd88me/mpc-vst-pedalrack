// Single-precision version of dk::Engine for real time. Built from an initialised double-precision engine (same matrices), and run on deviations from
// the DC operating point so that the transformers' large DC currents do not swamp float precision. Per sample: one vectorised column-oriented
// matrix-vector product (4-wide vectors, GCC/clang vector extension: SSE on x86, NEON on aarch64), a Newton solve on the tubes' control voltages
// started from a linear prediction, and the state updates. Checked against dk::Engine in tests/pultec_fast.cpp.
#pragma once
#include "dk_math.h"
#include "dk_circuit.h"
#include <cstring>

namespace dk {

template <typename T>
class FastEngineT {
public:
    static constexpr int LANES = 16 / (int)sizeof(T);
    static constexpr int MAXN = 64, MAXNU = 64, MAXT = 16, MAXM = 24, MAXL = 16, MAXC = 48;   // MAXT: nonlinear currents, MAXM: their control voltages
    typedef T vec __attribute__((vector_size(16)));

    void setMaxIter(int m) { maxIt_ = m; }
    void setFastV(bool on) { fastV_ = on; }   // closed-form voltage-space Newton for one or two single-control elements (opt-in)
    void setVTol(double rel, double abs) { vtolRel_ = T(rel); vtolAbs_ = T(abs); }   // voltage-space Newton stop: step < rel (1 + |v|) + abs (default 1e-9 / 1e-12)   // Eco tiers: cap the Newton iterations while the signal is small (see plugin-ba283)
    bool init(const Engine& e, double tol = 1e-4, bool voltageSpace = false, int maxIter = 300) {
        maxIt_ = maxIter;   // cap on voltage-space iterations per sample: bounds the cost in heavy clipping (the last iterate is used if it has not converged)
        vspace_ = voltageSpace;   // true: Newton on the control voltages from the start (robust in saturation); false: on the currents first, voltage space as a fallback   // Newton tolerance relative to the tube DC current; 1e-4 validated (docs/pultec-model.md)
        N_ = e.N_; nn_ = e.nn_; nl_ = e.nl_; nt_ = e.nt_; ncap_ = e.ncap_; nu_ = e.nu_; m_ = e.m_; T2_ = T(2.0 / e.T_); tol_ = T(tol);
        if (N_ > MAXN || nu_ > MAXNU || nt_ > MAXT || nl_ > MAXL || ncap_ > MAXC) return false;
        Np_ = (N_ + LANES - 1) / LANES * LANES;
        std::memset(H_, 0, sizeof H_); std::memset(Z_, 0, sizeof Z_); std::memset(xd_, 0, sizeof xd_);
        for (int j = 0; j < nu_; ++j) for (int r = 0; r < N_; ++r) H_[j][r] = T(e.H_[(size_t)r * nu_ + j]);
        for (int t = 0; t < nt_; ++t) for (int r = 0; r < N_; ++r) Z_[t][r] = T(e.Z_[(size_t)r * nt_ + t]);
        for (int r = 0; r < m_; ++r) for (int t = 0; t < nt_; ++t) Kc_[r][t] = T(e.Kc_[(size_t)r * nt_ + t]);
        auto slot = [&](int n) { return n >= 0 ? n : (n == IN ? N_ : N_ + 1); };
        for (int i = 0; i < ncap_; ++i) { ca_[i] = slot(e.c_.cs[i].a); cb_[i] = slot(e.c_.cs[i].b); geq_[i] = T(e.geq_[i]); }
        for (int j = 0; j < nl_; ++j) { la_[j] = slot(e.c_.ls[j].a); lb_[j] = slot(e.c_.ls[j].b); for (int k = 0; k < nl_; ++k) Lm_[j][k] = T(e.Lm_[(size_t)j * nl_ + k]); }
        for (int t = 0; t < nt_; ++t) {
            auto& el = e.c_.nls[t]; etype_[t] = el.type; nctl_[t] = el.nctl; ofs_[t] = e.ofs_[t];
            for (int q = 0; q < 8; ++q) ep_[t][q] = T(el.p[q]);
            for (int q = 0; q < el.nctl; ++q) { int r = ofs_[t] + q; cna_[r] = el.ca[q] >= 0 ? el.ca[q] : N_ + 1; cnb_[r] = el.cb[q] >= 0 ? el.cb[q] : N_ + 1;   /* ground: a slot kept at 0 */ vcdc_[r] = e.vcdc_[r]; elim_[r] = T(el.lim[q]); cel_[r] = t; cq_[r] = q; }
            double i, d[2]; e.eval(el, &e.vcdc_[ofs_[t]], i, d); idc_[t] = T(i);
            if (el.type == 1) { const double vd = std::min(e.vcdc_[ofs_[t]], 0.9); ep_[t][2] = T(el.p[0] * std::exp(vd / el.p[1])); ep_[t][3] = T((0.9 - vd) / el.p[1]); ep_[t][4] = T(vd); ep_[t][5] = (vd / el.p[1] < (sizeof(T) == 4 ? -60.0 : -200.0)) ? T(1) : T(0); }   // Is*exp(Vdc/nVt) directly: Idc + Is cancels to zero for a junction far in reverse   // junction in deviation form: dI = (Idc + IS) expm1(dv / nVt)
            toli_[t] = T(tol) * T(std::fabs(i)) + T(1e-10);   // relative to the DC current (T resolution)
        }
        for (int r = 0; r < N_; ++r) xdc_[r] = e.xdc_[r];
        std::memset(di1_, 0, sizeof di1_); std::memset(di2_, 0, sizeof di2_); std::memset(vcLast_, 0, sizeof vcLast_);
        std::memset(vcPrev_, 0, sizeof vcPrev_); std::memset(dcv_, 0, sizeof dcv_); std::memset(dci_, 0, sizeof dci_); std::memset(dli_, 0, sizeof dli_); std::memset(dlv_, 0, sizeof dlv_);
        iters_ = 0; samples_ = 0; fails_ = 0;
        return true;
    }
    int index(const Engine& e, const std::string& name) const { return e.index(name); }
    void process(T vin) {
        alignas(16) T du[MAXNU]; du[0] = vin; du[1] = T(0);
        for (int i = 0; i < ncap_; ++i) du[2 + i] = geq_[i] * dcv_[i] + dci_[i];
        for (int j = 0; j < nl_; ++j) { T s = 0; for (int k = 0; k < nl_; ++k) s += Lm_[j][k] * dli_[k]; du[2 + ncap_ + j] = -T2_ * s - dlv_[j]; }
        for (int r = 0; r < Np_; r += LANES) *(vec*)&xl_[r] = vec{};
        for (int j = 0; j < nu_; ++j) {
            T uj = du[j]; if (uj == T(0)) continue; vec b = uj - vec{};
            for (int r = 0; r < Np_; r += LANES) *(vec*)&xl_[r] += *(const vec*)&H_[j][r] * b;
        }
        newton();
        for (int r = 0; r < Np_; r += LANES) *(vec*)&xd_[r] = *(const vec*)&xl_[r];
        for (int t = 0; t < nt_; ++t) { T d = di_[t]; vec b = d - vec{}; for (int r = 0; r < Np_; r += LANES) *(vec*)&xd_[r] += *(const vec*)&Z_[t][r] * b; }
        xd_[N_] = vin; xd_[N_ + 1] = T(0);
        for (int i = 0; i < ncap_; ++i) {
            T v = xd_[ca_[i]] - xd_[cb_[i]], hist = geq_[i] * dcv_[i] + dci_[i];
            dci_[i] = geq_[i] * v - hist; dcv_[i] = v;
        }
        for (int j = 0; j < nl_; ++j) { dlv_[j] = xd_[la_[j]] - xd_[lb_[j]]; dli_[j] = xd_[nn_ + j]; }
    }
    double value(int idx) const { return xdc_[idx] + xd_[idx]; }
    T deviation(int idx) const { return xd_[idx]; }               // signal part only (no DC)
    // Take the matrices (not the states) from another engine of the same topology: used to follow a control change without a click.
    void adoptCoeffs(const FastEngineT& s) {
        std::memcpy(H_, s.H_, sizeof H_); std::memcpy(Z_, s.Z_, sizeof Z_); std::memcpy(Kc_, s.Kc_, sizeof Kc_);
        std::memcpy(Lm_, s.Lm_, sizeof Lm_); std::memcpy(geq_, s.geq_, sizeof geq_);
        std::memcpy(toli_, s.toli_, sizeof toli_); tol_ = s.tol_;   // the quality tier (Newton tolerance) follows a live change too
    }
    double meanIters() const { return samples_ ? double(iters_) / samples_ : 0; }
    long fails() const { return fails_; }
    long fallbacks() const { return slow_; }

private:
    int N_ = 0, Np_ = 0, nn_ = 0, nl_ = 0, nt_ = 0, ncap_ = 0, nu_ = 0, m_ = 0; T T2_ = 0, tol_ = T(1e-6);
    alignas(16) T H_[MAXNU][MAXN]; alignas(16) T Z_[MAXT][MAXN]; alignas(16) T xl_[MAXN]; alignas(16) T xd_[MAXN + 4];
    T toli_[MAXT], di1_[MAXT], di2_[MAXT]; T Kc_[MAXM][MAXT], Lm_[MAXL][MAXL], geq_[MAXC], dcv_[MAXC], dci_[MAXC], dli_[MAXL], dlv_[MAXL];
    int ca_[MAXC], cb_[MAXC], la_[MAXL], lb_[MAXL], etype_[MAXT], nctl_[MAXT], ofs_[MAXT], cna_[MAXM], cnb_[MAXM], cel_[MAXM], cq_[MAXM]; T elim_[MAXM];
    T ep_[MAXT][8], idc_[MAXT], di_[MAXT];
    double vcdc_[MAXM]; double xdc_[MAXN];
    long iters_ = 0, samples_ = 0, fails_ = 0, slow_ = 0; bool vspace_ = false; int maxIt_ = 300; T vcLast_[MAXM]; T vtolRel_ = T(1e-9), vtolAbs_ = T(1e-12); int lastIt_ = 0; bool fastV_ = false; T vcPrev_[MAXM] = {};

    // current and derivatives for one element at absolute control voltages (single precision)
    // Deviation current and derivatives of one element. Tubes: vc are absolute control voltages (idc is subtracted here);
    // junctions: vc[0] is the deviation from the DC point and the result is computed without cancellation.
    static inline void evalf(int type, const T* p, const T* vc, T idc, T& di, T* d) {
        if (type == 3) {   // anti-parallel pair (DC point 0 V: vc is the deviation), continued linearly beyond +-0.9 V
            const T nvt = p[1], v = vc[0], a = std::fabs(v), vmax = T(0.9);
            if (a > vmax) { const T ep = dk::fexp(vmax / nvt), em = T(1) / ep, g = p[0] / nvt * (ep + em); di = std::copysign(p[0] * (ep - em) + g * (a - vmax), v); d[0] = g; }
            else { const T ep = dk::fexp(v / nvt), em = T(1) / ep; di = p[0] * (ep - em); d[0] = p[0] / nvt * (ep + em); }
            (void)idc; return;
        }
        if (type == 1) {
            const T nvt = p[1], x = std::fmin(vc[0] / nvt, p[3]);
            if (p[5] == T(0)) { const T ex = dk::fexp(x); di = p[2] * dk::fexpm1(x); d[0] = p[2] / nvt * ex; }
            else { const T ex = dk::fexp(p[4] / nvt + x); di = p[0] * (ex - T(1)) - idc; d[0] = p[0] / nvt * ex; }   // junction deep in reverse at DC: absolute form, the sum in the exponent cannot overflow
            return;
        }
        const T mu = p[0], ex = p[1], kg1 = p[2], kp = p[3], kvb = p[4], vgk = vc[0], vpk = vc[1];
        T s = std::sqrt(kvb + vpk * vpk), arg = kp * (T(1) / mu + vgk / s), sp, sig;
        if (arg > T(20.)) { sp = arg; sig = T(1); } else if (arg < -T(20.)) { sp = std::exp(arg); sig = sp; } else { T e = std::exp(arg); sp = std::log1p(e); sig = e / (T(1) + e); }
        T e1 = vpk / kp * sp;
        if (e1 <= T(1e-9)) { di = -idc; d[0] = d[1] = T(0); return; }
        T pw = ex == T(1) ? e1 : std::pow(e1, ex);
        di = pw / kg1 - idc;
        T dI = ex == T(1) ? T(1) / kg1 : ex * pw / e1 / kg1;
        d[0] = dI * vpk * sig / s; d[1] = dI * (sp / kp - vpk * vpk * vgk * sig / (s * s * s));
    }

    // Voltage-space Newton on the control voltages (deviations), with per-control step limits: slower per iteration but robust in saturation. dI in/out.
    bool newtonV(const T* vl, T* dI) {
        if (fastV_ && m_ <= 2 && nt_ == m_) return newtonV12(vl, dI);
        T vc[MAXM], f[MAXM], J[MAXM][MAXM], dd[2 * MAXT], di[MAXT];
        for (int r = 0; r < m_; ++r) vc[r] = vcLast_[r];     // start from the previous sample's junction voltages (as the reference engine does): much better than the previous currents for stiff exponentials
        for (int it = 0; it < maxIt_; ++it) {
            for (int t = 0; t < nt_; ++t) {
                T a[2]; for (int q = 0; q < nctl_[t]; ++q) { int r = ofs_[t] + q; a[q] = etype_[t] != 0 ? vc[r] : T(vcdc_[r] + vc[r]); }
                evalf(etype_[t], ep_[t], a, idc_[t], di[t], &dd[2 * t]);
            }
            for (int r = 0; r < m_; ++r) {
                T s = vc[r] - vl[r]; for (int j = 0; j < nt_; ++j) s -= Kc_[r][j] * di[j]; f[r] = s;
                for (int q = 0; q < m_; ++q) J[r][q] = (r == q) ? T(1) : T(0);
                for (int j = 0; j < nt_; ++j) for (int q = 0; q < nctl_[j]; ++q) J[r][ofs_[j] + q] -= Kc_[r][j] * dd[2 * j + q];
            }
            for (int c = 0; c < m_; ++c) {
                int p = c; for (int r = c + 1; r < m_; ++r) if (std::fabs(J[r][c]) > std::fabs(J[p][c])) p = r;
                if (p != c) { for (int q = 0; q < m_; ++q) std::swap(J[c][q], J[p][q]); std::swap(f[c], f[p]); }
                for (int r = c + 1; r < m_; ++r) { T fac = J[r][c] / J[c][c]; for (int q = c; q < m_; ++q) J[r][q] -= fac * J[c][q]; f[r] -= fac * f[c]; }
            }
            for (int r = m_ - 1; r >= 0; --r) { T s = f[r]; for (int q = r + 1; q < m_; ++q) s -= J[r][q] * f[q]; f[r] = s / J[r][r]; }
            const T damp = it > 60 ? T(0.5) : T(1); bool conv = true;
            for (int r = 0; r < m_; ++r) { T d = std::fmax(-elim_[r], std::fmin(elim_[r], f[r] * damp)); vc[r] -= d; if (std::fabs(d) > vtolRel_ * (T(1) + std::fabs(vc[r])) + vtolAbs_) conv = false; }
            if (conv) { for (int t = 0; t < nt_; ++t) dI[t] = di[t]; for (int r = 0; r < m_; ++r) vcLast_[r] = vc[r]; lastIt_ = it + 1; return true; }
        }
        for (int t = 0; t < nt_; ++t) dI[t] = di[t];
        for (int r = 0; r < m_; ++r) vcLast_[r] = vc[r];
        lastIt_ = maxIt_; return false;
    }

    // Voltage-space Newton for one or two single-control elements (a diode / diode pair, or a transistor's two junctions): closed-form 1x1 / 2x2
    // solves, started from a linear prediction of the last two samples' control voltages, same step limits and stop test as newtonV.
    bool newtonV12(const T* vl, T* dI) {
        T vc[2], di[2], d[2][2];
        for (int r = 0; r < m_; ++r) { const T pr = T(2) * vcLast_[r] - vcPrev_[r], lo = vcLast_[r] - elim_[r], hi = vcLast_[r] + elim_[r]; vc[r] = std::fmin(hi, std::fmax(lo, pr)); }
        for (int it = 0; it < maxIt_; ++it) {
            for (int t = 0; t < m_; ++t) { T a = vc[t]; evalf(etype_[t], ep_[t], &a, idc_[t], di[t], d[t]); }
            T f0 = vc[0] - vl[0] - Kc_[0][0] * di[0], step0, step1 = 0;
            if (m_ == 1) { const T j = T(1) - Kc_[0][0] * d[0][0]; step0 = f0 / j; }
            else {
                f0 -= Kc_[0][1] * di[1]; const T f1 = vc[1] - vl[1] - Kc_[1][0] * di[0] - Kc_[1][1] * di[1];
                const T a = T(1) - Kc_[0][0] * d[0][0], b = -Kc_[0][1] * d[1][0], c = -Kc_[1][0] * d[0][0], e = T(1) - Kc_[1][1] * d[1][0];
                const T det = a * e - b * c; step0 = (e * f0 - b * f1) / det; step1 = (a * f1 - c * f0) / det;
            }
            const T damp = it > 60 ? T(0.5) : T(1); bool conv = true; const T st[2] = {step0, step1};
            for (int r = 0; r < m_; ++r) { T dv = std::fmax(-elim_[r], std::fmin(elim_[r], st[r] * damp)); vc[r] -= dv; if (std::fabs(dv) > vtolRel_ * (T(1) + std::fabs(vc[r])) + vtolAbs_) conv = false; }
            if (conv) {
                for (int t = 0; t < m_; ++t) dI[t] = di[t] - d[t][0] * (st[t] * damp);   // first order from the last evaluation (the step was below the stop test)
                for (int r = 0; r < m_; ++r) { vcPrev_[r] = vcLast_[r]; vcLast_[r] = vc[r]; }
                lastIt_ = it + 1; return true;
            }
        }
        for (int t = 0; t < m_; ++t) dI[t] = di[t];
        for (int r = 0; r < m_; ++r) { vcPrev_[r] = vcLast_[r]; vcLast_[r] = vc[r]; }
        lastIt_ = maxIt_; return false;
    }

    // Newton on the nonlinear elements' deviation currents (one unknown per element): the control voltages are vl + K dI.
    void newton() {
        if (nt_ == 0) return;
        T vl[MAXM], dd[2 * MAXT], g[MAXT], J[MAXT][MAXT], dI[MAXT], iN[MAXT];
        xl_[N_ + 1] = T(0);
        for (int r = 0; r < m_; ++r) vl[r] = xl_[cna_[r]] - xl_[cnb_[r]];
        for (int t = 0; t < nt_; ++t) dI[t] = T(2.) * di1_[t] - di2_[t];                // linear prediction
        int it = 0; bool ok = false;
        if (vspace_) { for (int t = 0; t < nt_; ++t) dI[t] = di1_[t]; ok = newtonV(vl, dI); for (int t = 0; t < nt_; ++t) { di_[t] = dI[t]; di2_[t] = di1_[t]; di1_[t] = dI[t]; } iters_ += lastIt_; ++samples_; if (!ok) ++fails_; return; }
        for (; it < 40; ++it) {
            for (int t = 0; t < nt_; ++t) {
                T vc[2];
                for (int q = 0; q < nctl_[t]; ++q) { int r = ofs_[t] + q; T v = vl[r]; for (int j = 0; j < nt_; ++j) v += Kc_[r][j] * dI[j]; vc[q] = etype_[t] != 0 ? v : T(vcdc_[r] + v); }
                T di; evalf(etype_[t], ep_[t], vc, idc_[t], di, &dd[2 * t]);
                iN[t] = di; g[t] = dI[t] - iN[t];
            }
            for (int t = 0; t < nt_; ++t) for (int j = 0; j < nt_; ++j) { T s = (t == j ? T(1) : T(0)); for (int q = 0; q < nctl_[t]; ++q) s -= dd[2 * t + q] * Kc_[ofs_[t] + q][j]; J[t][j] = s; }
            for (int c = 0; c < nt_; ++c) {
                int p = c; for (int r = c + 1; r < nt_; ++r) if (std::fabs(J[r][c]) > std::fabs(J[p][c])) p = r;
                if (p != c) { for (int q = 0; q < nt_; ++q) std::swap(J[c][q], J[p][q]); std::swap(g[c], g[p]); }
                T inv = T(1) / J[c][c];
                for (int r = c + 1; r < nt_; ++r) { T fac = J[r][c] * inv; for (int q = c; q < nt_; ++q) J[r][q] -= fac * J[c][q]; g[r] -= fac * g[c]; }
            }
            for (int r = nt_ - 1; r >= 0; --r) { T s = g[r]; for (int q = r + 1; q < nt_; ++q) s -= J[r][q] * g[q]; g[r] = s / J[r][r]; }
            T damp = it > 20 ? T(0.5) : T(1); bool conv = true;
            for (int t = 0; t < nt_; ++t) if (std::fabs(g[t]) >= toli_[t]) conv = false;     // converged when the FULL Newton step is small (a limited step is not convergence)
            for (int t = 0; t < nt_; ++t) for (int q = 0; q < nctl_[t]; ++q) {       // limit every junction's voltage step (as the double engine does): scale the whole step
                int r = ofs_[t] + q; if (etype_[t] == 0) continue;
                T dv = 0; for (int j = 0; j < nt_; ++j) dv += Kc_[r][j] * g[j];
                T a = elim_[r] / (std::fabs(dv) * damp + T(1e-30)); if (a < T(1)) damp = damp * a;
            }
            for (int t = 0; t < nt_; ++t) dI[t] -= g[t] * damp;
            if (conv) { ok = true; ++it; break; }
        }
        if (!ok) { for (int t = 0; t < nt_; ++t) dI[t] = di1_[t]; ok = newtonV(vl, dI); ++slow_; }   // rare: heavy clipping; restart in voltage space with step limits
        for (int t = 0; t < nt_; ++t) { di_[t] = dI[t]; di2_[t] = di1_[t]; di1_[t] = dI[t]; }
        for (int r = 0; r < m_; ++r) { T v = vl[r]; for (int j = 0; j < nt_; ++j) v += Kc_[r][j] * dI[j]; vcLast_[r] = v; }
        iters_ += it; ++samples_; if (!ok) ++fails_;
    }
};

using FastEngine = FastEngineT<float>;     // real-time default: deviation form in single precision
using FastEngineD = FastEngineT<double>;   // for circuits with a very slow near-marginal mode (single-precision rounding can make it grow)

} // namespace dk

