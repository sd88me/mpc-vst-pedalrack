"""ngspice reference for tests/ds1_check.cpp: netlists/ds1.cir with the real-time engine's device assumptions (BJTs without Early effect / charge,
diodes without series resistance / charge); output level and THD at 1 kHz, DIST 0 / 0.5 / 1, inputs 0.01 / 0.1 / 0.5 V peak, TONE 0.5, LEVEL 1."""
import re, subprocess, math
net = open("../netlists/ds1.cir").read()
net = net.replace(".model Q2240 NPN (IS=2e-14 BF=300 VAF=100 CJC=3p CJE=8p TF=0.4n)", ".model Q2240 NPN (IS=2e-14 BF=300)")
net = net.replace(".model Q732 NPN (IS=2e-14 BF=250 VAF=100 CJC=4p CJE=10p TF=0.5n)", ".model Q732 NPN (IS=2e-14 BF=250)")
net = net.replace(".model DSI D (IS=2.52e-9 N=1.752 RS=0.568 CJO=4p)", ".model DSI D (IS=2.52e-9 N=1.752)")
net = net.replace("V45  v45  0     4.5", "R45a v9 v45 10k\nR45b v45 0 10k\nC45 v45 0 47u")   # the pedal's reference, as the real-time engine
open("/tmp/ds1_em.cir", "w").write(net)
for d in (0.0, 0.5, 1.0):
    for pk in (0.01, 0.1, 0.5):
        s = f"* ref\n.include /tmp/ds1_em.cir\n.param DIST={d} TONE=0.5 LEVEL=1 VLIM=3.5\nVIN in 0 DC 0 SIN(0 {pk} 1k)\nX1 in out ds1\n.options method=gear\n.control\ntran 2u 1.2 1.0 2u\nfourier 1k v(out)\n.endc\n.end\n"
        open("/tmp/r.cir", "w").write(s)
        o = subprocess.run(["ngspice", "-b", "/tmp/r.cir"], capture_output=True, text=True).stdout
        m = re.search(r"THD:\s*([-\d.e+]+)", o)
        if not m: print(f"dist {d} in {pk}: failed", o[-300:]); continue
        a1 = float(re.search(r"^\s*1\s+\S+\s+([-\d.e+]+)", o, re.M).group(1))
        print(f"dist {d:.1f} in {pk:.2f} V pk: out {a1:.4f} V pk  THD {float(m.group(1)):.2f} %")
