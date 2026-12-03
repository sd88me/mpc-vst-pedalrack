#!/usr/bin/env python3
"""OTA filters (the project's own SPICE netlists, ~/mpc-vst-profit5/circuits) against src/ota_filter.h: harmonics of OUT4 for a sine current into stage 1.

  docker run --rm -u $(id -u) -e MPLCONFIGDIR=/tmp -v ~/mpc-vst-analogspice:/w -v ~/mpc-vst-profit5:/p drive-circuits-tools python3 -I sim/ota_ref.py
"""
import os, re, subprocess, sys, shutil, numpy as np
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); P5 = os.environ.get("P5", "/p/circuits" if os.path.isdir("/p/circuits") else os.path.expanduser("~/mpc-vst-profit5/circuits"))
TMP = "/tmp/ota"; os.makedirs(TMP, exist_ok=True)
BIN = os.path.join(TMP, "ota_run")
subprocess.run(["g++", "-O2", "-std=c++17", "-o", BIN, os.path.join(ROOT, "tests/ota_run.cpp")], check=True)

def spice(model, cutoff, res, vin, f, periods=20, settle_periods=None):
    src = open(os.path.join(P5, "vcf2040.cir" if model == 0 else "vcf3320.cir")).read()
    rin = 10e3 if model == 0 else 91e3
    if model == 0:
        src = re.sub(r"\.param vt=.*", f".param vt=0.025693 iabc={cutoff} ic={res} imix=0", src)
        src = re.sub(r"^Iin 0 in1 .*$", f"Iin 0 in1 SIN(0 {vin/rin} {f})", src, flags=re.M)
    else:
        src = re.sub(r"\.param a=.*", f".param a={cutoff} icr={res} iref=63u c=150p", src)
        src = re.sub(r"^Iin 0 n1 .*$", f"Iin 0 n1 SIN(0 {vin/rin} {f})", src, flags=re.M)
    tau = 4 / (2 * np.pi * (637 if model == 0 else 1000) * (cutoff / 10.28e-6 if model == 0 else cutoff / 0.0857))
    settle = max(0.3, 20 * tau)
    settle = np.ceil(settle * f) / f; tstop = settle + periods / f
    n = 4096; dt = 1.0 / (f * 512)
    deck = src + f"""
.options reltol=1e-5 abstol=1e-15 method=gear
.control
set noaskquit
set filetype=ascii
tran {dt/4} {tstop} {settle} uic
linearize v(o4)
wrdata {TMP}/o4.txt v(o4)
.endc
.end
"""
    open(os.path.join(TMP, "d.cir"), "w").write(deck)
    r = subprocess.run(["ngspice", "-b", os.path.join(TMP, "d.cir")], capture_output=True, text=True, cwd=P5)
    d = np.loadtxt(os.path.join(TMP, "o4.txt"))
    t, y = d[:, 0], d[:, 1]
    tt = settle + np.arange(periods * 512) / (f * 512)
    y = np.interp(tt, t, y)
    H = lambda h: 2 * np.mean(y * np.exp(-2j * np.pi * h * (tt) * f))
    h1 = H(1)
    return abs(h1), np.degrees(np.angle(h1)), [20 * np.log10(abs(H(h)) / abs(h1) + 1e-30) for h in (2, 3, 4, 5)], np.max(np.abs(y))

def ours(model, cutoff, res, vin, f, fs):
    out = subprocess.run([BIN, str(model), str(cutoff), str(res), str(vin), str(f), str(fs)], capture_output=True, text=True).stdout.strip()
    m = re.match(r"H1 (\S+) V phase (\S+) deg\s+H2 (\S+) H3 (\S+) H4 (\S+) H5 (\S+) dB\s+peak (\S+)\s+newton (\S+) fails (\d+)", out)
    g = [float(x) for x in m.groups()]
    return g[0], g[1], g[2:6], g[6], g[7], int(g[8])

CASES = [
    # model, cutoff param, res param, Vin (V into the stage's input resistor), f
    (0, 10.28e-6, 0, 0.5, 300), (0, 10.28e-6, 0, 0.5, 1000), (0, 10.28e-6, 0, 5, 300), (0, 10.28e-6, 0, 20, 300),
    (0, 10.28e-6, 200e-6, 0.5, 600), (0, 10.28e-6, 280e-6, 0.1, 600), (0, 10.28e-6, 280e-6, 2, 600),
    (0, 100e-6, 0, 0.5, 4000), (0, 100e-6, 200e-6, 0.5, 4000),
    (1, 0.0857, 0, 0.5, 300), (1, 0.0857, 0, 0.5, 1000), (1, 0.0857, 0, 8, 300), (1, 0.0857, 0, 40, 300),
    (1, 0.0857, 20e-6, 0.5, 600), (1, 0.0857, 50e-6, 0.1, 1000), (1, 0.0857, 50e-6, 2, 1000),
    (1, 0.5, 0, 0.5, 4000), (1, 0.5, 30e-6, 0.5, 4000),
]
FS = 96000
for model, cut, res, vin, f in CASES:
    fs = int(round(FS / f)) * f   # whole samples per period
    a = spice(model, cut, res, vin, f); b = ours(model, cut, res, vin, f, fs)
    print(f"{'2040' if model == 0 else '3320'} cut {cut:.3g} res {res:.3g} Vin {vin:g} V {f:g} Hz | ngspice H1 {a[0]:.5f} ph {a[1]:7.2f} H2 {a[2][0]:6.1f} H3 {a[2][1]:6.1f} pk {a[3]:.3f} | ours H1 {b[0]:.5f} ph {b[1]:7.2f} H2 {b[2][0]:6.1f} H3 {b[2][1]:6.1f} pk {b[3]:.3f} newton {b[4]:.2f} fails {b[5]}  dH1 {20*np.log10(b[0]/a[0]):+.3f} dB", flush=True)
