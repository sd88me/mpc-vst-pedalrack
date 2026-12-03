# Four-pole OTA filters: Type A (SSM 2040 cells) and Type B (CEM 3320 cells)

Source circuits: the project's own SPICE netlists in `~/mpc-vst-profit5/circuits/` (`vcf2040.cir`, `vcf3320.cir`; MIT), themselves transcribed from the Prophet-5 service manuals (Rev 2 SD411, Rev 3 SD432 / TM1000D) and the SSM 2040 / CEM 3320 datasheets;
their derivations and the assumptions in them are in that repo's `docs/CIRCUIT.md`. Solver: `src/ota_filter.h`. Checked against ngspice by `sim/ota_ref.py` (harness `tests/ota_run.cpp`); plugin checks `tests/plugin_check_filter.cpp`, bench `tests/plugin_bench_filter.cpp`.

## Method

Per sample, the four capacitor voltages are the unknowns; trapezoidal rule on each capacitor, Newton on the four equations with an analytic Jacobian (a dense 4 x 4 elimination), a halving line search, start from the last sample.
The high-pass in the resonance loop (C413 / R471, or C4165 / R4468) and the Q network (3320: 51k, 3.6k, 3k + 10 uF) are solved inside the same step (their states are algebraic in the trial output), so the loop has no unit delay.
The **cutoff is a number per sample** (Iabc for Type A, the cells' gain `a` for Type B) and so is the resonance current (Ic, Icr): nothing is rebuilt when they move, so envelope and LFO modulation at audio rate cost nothing extra.
The 2 Newton iterations per sample is the norm (1.6 to 2.5 in every test, no failures).

**Netlist constants kept as they are:** Type A cell I = -Iabc tanh(u / 2Vt) (gm = Iabc / 2Vt), network 10k / 10k / 200 ohm, 1 nF, swing limit as a 10 mS leak beyond +-1 V on the capacitor, x20 stage clipped at 13.5 V, resonance VCA I = Ic h / 14 V;
Type B cell -a Iref tanh(i / Iref) (Iref 63 uA, an assumption in the netlist), 100k || 1M feedback, 91k coupling, 150 pF, leak beyond +-6 V, x3.4 stage clipped at 13.5 V, Q VCA -Icr tanh(v gm / Icr) with gm = 2.24 mmho x Icr / (Icr + 122.5 uA).

## Validation against ngspice (sine into stage 1, harmonics of OUT4 at 96 kHz)

| Case | ngspice H1 | ours | difference |
|---|---|---|---|
| A, 0.5 V, 300 Hz, no resonance | 0.32604 V | 0.32603 | -0.000 dB |
| A, 5 V (cells clipping), 300 Hz | 0.89723 | 0.89720 | -0.000 dB; H3 -23.8 dB both |
| A, 20 V, 300 Hz | 0.91021 | 0.91017 | H3 -22.8 dB both |
| A, Ic = 280 uA (near oscillation), 2 V, 600 Hz | 0.42691 | 0.42668 | -0.005 dB; H3 -35.4 / -35.5 |
| B, 0.5 V, 300 Hz | 0.41917 | 0.41917 | -0.000 dB |
| B, 40 V (hard clip), 300 Hz | 6.45888 | 6.45841 | -0.001 dB; H3 -19.0 both |
| B, Icr = 50 uA, 2 V, 1 kHz | 1.43223 | 1.43064 | -0.010 dB |
| 4 kHz cases, 96 kHz | | | -0.06 / +0.10 dB: trapezoid frequency warping, falls as 1/fs^2 (192 kHz and 384 kHz converge to ngspice) |

One case (B, Icr = 50 uA, 0.1 V, 1 kHz) is a self-oscillating limit cycle that differs in phase from ngspice's (same peak, 1.274 vs 1.275 V); the 1 kHz harmonic of a free-running oscillation is not a comparable quantity.

## Plugin: Four Pole Filter Beta (plugin-filter/, uid FpFB; both types, stereo)

Controls: Cutoff (20 Hz to 20 kHz), Resonance 0 to 10 (the instruments' own RES scale: Type A Ic = (RES - 0.65) / 30k, Type B Icr = RES / 200k), Drive (-12 to +24 dB), Output (-24 to +24), Type (A / B), Mix, Quality (Normal = solver at 2x the host rate, Eco = 1x), Env Amount (+-4 octaves, a follower with 3 ms attack and 120 ms release), LFO Rate and Depth (octaves).
**Cutoff is the pole frequency** (where the resonance peaks and the filter self-oscillates; the -3 dB point with no resonance is 0.435 of it, as for any four equal poles). Type A's pole law is computed from the circuit (gm / 52 / 2 pi C: the 200 ohm shunts make it 612 Hz at Iabc = 10.28 uA, not the 637 Hz of the datasheet's idealisation).
The trapezoid rule is pre-warped so the pole lands on the knob at any cutoff.
**Level convention (an assumption):** 0 dBFS = 0.5 V into the input network; the small-signal gain at zero resonance is unity at every Drive (the output is divided by the drive gain), so Drive changes only how hard the cells are pushed. Resonance loses passband gain exactly as the circuits do (about -13 dB at RES 8 below the cutoff).
A safety soft clip above 1.5 (ceiling 2.0) acts on the filter output only, because Type B's self-oscillation is far above full scale.

Measured through the plugin (48 kHz): the pole frequency is at -12.0 dB (four poles at -3 dB each) for every cutoff (100 Hz to 5 kHz); self-oscillation at RES 10 with cutoff 1000 Hz: **1011 Hz (A), 953 Hz (B)**;
THD of a 300 Hz tone at 0 dBFS (cutoff 1 kHz): Type A 0.013 % at 0 dB drive, 9.0 % at +12 dB (the +-1 V swing limit); Type B 0.003 % at 0 dB drive, 0.18 % at +18 dB, 3.0 % at +24 dB. Type switch: cross-fade over 512 samples, no click (largest sample step equal to the steady tone's).
CPU, stereo, 48 kHz, 128-frame blocks: Live III A76 (core 5) **19 to 24 % (Type A), 18 to 26 % (Type B)** at Normal quality, **about 10 %** at Eco; x86 9 to 12 % / 4.5 %.

Not done: the CEM 3320 Rev 4 reissue's output Q compensation (not traced), cutoff temperature behaviour, the exponential converter's error (the plugin sets Iabc exactly), the chips' input offsets; a native skin; a listen test.

---

# Mono Filter Beta (plugin-ir3109/, uid MoFB): the SH-101's IR3109 filter, 2026-11-24

Circuit and solver: Lemus's `Ir3109Vcf` (`machines/sh101/core/vcf_ir3109.{h,cpp}`, **AGPL-3.0**, commit 48f10291 of the Lemus tree), copied into `plugin-ir3109/src/lemus/` with one change: the +14 V constant it took from the oscillator header (14.3 V, as measured there) is declared in the file. Its documentation, parts and sources are Lemus's (`docs/circuit-filter.md`, `docs/model-filter.md`: four OTA integrators with 68k / 68k / 560 networks and 240 pF, buffers and mirror saturation from the transistor-level decode, the TR26 / TR27 resonance loop with the D30 / D31 clamp). The plugin is therefore AGPL-3.0 (licence file in the plugin folder), unlike the MIT Four Pole Filter.
Our part (`MonoFilter.cpp`): the input as a Thevenin source into stage 1 through 68k (stage gain -1), cutoff as the OTAs' bias current from a table of `poleHz(I_ABC)`, resonance as VR18's travel, the same envelope follower / LFO / Drive / Mix / Output as the other filter, the 20 uV noise Lemus adds at the mixer node so self-oscillation starts from silence, the circuit run at 4x (Normal) or 2x (Eco) the host rate through the shared half-band oversamplers.
Unlike the Profit-5 pair, the expo converter's compression at the top (Lemus's knee at 408 uA, fitted to a Juno-106 voice's IR3109) is *not* applied: Cutoff sets the pole frequency directly.

Measured through the plugin (48 kHz): pole frequency at -12.1 dB (four poles) for every cutoff from 100 Hz to 5 kHz; self-oscillation at RES 10, cutoff 1000 Hz, silence in: **1002 Hz**, rms 0.70; resonance peak +25.7 dB at RES 8 (the SH-101's loop gain, nothing clamps it but the diode); Eco and Normal agree to 0.01 dB (0.5 dB in a few off-peak resonant points). THD of a 300 Hz tone at 0 dBFS (cutoff 1 kHz): 0.10 % at -12 dB drive, 0.38 % at 0 dB, 8.3 % at +6 dB, 17 % at +12 dB (the buffers' tops).
CPU, stereo, 48 kHz: Live III A76 **21 % clean, 30-38 % with resonance, driven or self-oscillating (Normal, 4x)**; Eco 16-21 %. x86: 11-19 % / 8-10 %.
Assumption: 0 dBFS = 1 V at the mixer node. Juno-6 / Juno-106 variants (different resonance network and cutoff laws, KR-106 as the oracle) are not done.

---

# Juno Filter Beta (plugin-juno/, uid JnFB, GPL-3.0): Juno-6 and Juno-106 resonance laws, 2026-11-24

**What is and is not known.** The Juno-106's module board (service notes p. 12, `~/mpc-vst-jn106/docs/juno-serv.pdf`, read 2026-11-24) puts the whole filter and VCA in one custom chip per voice (A1QH800170, pins VCF IN, RESO CONT, VCF CONT, VCF OUT, VCA IN / CONT / OUT); outside it are only the control networks (Tr18 / R107 27k / the 20 kB RESO trimmer / R109 680k for the resonance control, VR29 / VR26 in the drawing, the WIDTH 5 kB trimmer, the frequency control). **No internals are published**, so the filter cannot be "solved from the schematic" as the SH-101's was. The model is therefore inferred:
- the four stages are the IR3109's (Lemus compared an SH-101 filter with a Juno-106 voice and found the same 68k / 560 ohm / 240 pF per stage; solver model kJuno in `src/ota_filter.h`: pole law (I / 2Vt) / (2 + 68k / 560) / (2 pi 242.65 pF) = 248 Hz at 2.4 uA, which is Lemus's "250 Hz per stage at V9 = 0");
- the resonance is the structure the KR-106 emulation reads out of the chip (a BA662-style differential pair whose inputs see the source and the filter output, the source at 0.458 of the feedback's weight: its `kInputRatio / kDirectGain`), as I = (k / 68k) V0 tanh((0.458 Vin - OUT4) / V0) into stage 1 with V0 = 2Vt / 0.0148 = 3.47 V (the 100k / 1.5k divider); this gives the Juno's passband compensation (the bass does not fall with resonance as it does in the SH-101 and the Profit-5);
- k against the knob is the KR-106 author's hardware-fitted law: Juno-6 `0.811 (e^(2.128 r) - 1)`, soft-clipped above 3; Juno-106 a quartic with a knee and a self-oscillation boost (constants from GPL-3.0 code, hence the licence). The two types differ only in this law (their frequency-slider laws are control-panel laws, which a Hz cutoff does not need).
- the swing limit (+-2.5 V) and 0 dBFS = 1 V into 68k are assumptions.

Measured through the plugin: pole frequency at -12.0 dB for every cutoff; resonance 100 Hz level against the passband at RES 5: -3.4 dB (Juno-6), -4.2 dB (Juno-106), against -9.7 dB for the SH-101-style loop at the same setting; self-oscillation at RES 10 and cutoff 1000 Hz: 1010 Hz (Juno-6), 997 Hz (Juno-106); the Juno-106's resonance rises more slowly to RES 8 (peak +13 dB) and steeply above (+20 dB at 9); the Juno-6's is exponential (+16 dB at 8, +29 dB at 9).
CPU, stereo, 48 kHz: Live III A76 22 % clean, 22-30 % with resonance / self-oscillation (Normal, 2x); Eco about 10 %. Type switch: cross-fade, no click.
Not verified against any Juno measurement of our own: until someone measures a unit, treat the resonance behaviour as the KR-106 author's calibration carried into a circuit-like loop. The OTA limit V0 and the swing limit set the self-oscillation amplitude and distortion and are not calibrated at all.

**Update (same day): peak-pull correction added** (`peakPull()` in JunoFilter.cpp, the KR-106's fit exp(logM(k)) on the pole frequency, fading out between k = 3.7 and 4.4). `tests/juno_compare.cpp` now shows our response within 0.1-0.2 dB of the KR-106 VCF at every resonance setting from 0 to 9 for the Juno-106 law, and for the Juno-6 law up to RES 8 (RES 9: peak 25.3 dB against 27.5 dB, where the Juno-6's k is in its soft-clip region); self-oscillation pitch is unchanged (within 1 %). The correction is an empirical fit to hardware, not circuit behaviour; the circuit loop alone pulled the peak about 4 semitones low at mid resonance.

---

# Ladder Filter Beta (plugin-ladder/, uid LdFB, GPL-3.0): the Minimoog-style transistor ladder, 2026-11-24

Circuit and solver: board 4's ladder from the CA-72 engine (`plugin-ladder/engine/ca72`, vendored unchanged from `~/mpc-vst-model72/engine/ca72`, itself idlefoundry/ca-72, **GPL-3.0-or-later**): nine states, exponential transistor laws with RB/RE/IKF, junction and diffusion capacitances, the input pair's base currents, the gain-recovery output stage (tabulated), solved without delay (trapezoidal, Newton) at 2x (Normal) or 4x (High). Our part: `engine/ladder-fx` (Rust, C ABI: the audio drives the filter as one oscillator channel of the mixer bus through its real source / volume / 33K network; cutoff -> tail current through the circuit's own corner I1 / 4 C Vt; EMPHASIS = the voice's R14 law `emphasis_r14` (its calibration to the hardware reference's passband loss); the mixer's hiss so it self-oscillates from silence) and `src/Ladder.cpp` (the MPC front end: Drive, Output, Mix, Env, LFO, quality cross-fade). Build: `plugin-ladder/build_engine.sh` (Docker image of the Model-72 port), then the zig commands in this session's history (no script yet for the final link).
**Cutoff correction:** the circuit's self-oscillation pitch measured 5.7 % flat above 500 Hz and sharp below 300 Hz against the corner law; a table (`pitch_ratio`, `tests/ladder_osc.cpp`) makes Cutoff the oscillation pitch within 0.1 % from 315 Hz to 12 kHz. Below about 300 Hz the filter does not self-oscillate at EMPHASIS 10 (no sustained peak), so there is no pitch to match; the response there is the circuit's own (the 15 Hz output coupling and the stages' leakage act).
Measured through the plugin (48 kHz): at EMPHASIS 0 the corner is at -10.4 dB (not -12: a ladder is not four equal real poles) and 0.1x of the cutoff is flat to 0.25 dB; EMPHASIS 8.5 peaks +9.8 dB at the cutoff with the bass 12 dB down (the ladder's passband loss, as the original); self-oscillation at 250 / 1000 / 4000 Hz settings 256 / 961 / 3782 Hz before the correction. THD of 300 Hz at 0 dBFS (cutoff 1 kHz): 0.34 % at -12 dB drive, 1.5 % at 0 dB, 8 % at +12 dB (a ladder distorts earlier than the OTA filters, as expected).
CPU, stereo, 48 kHz: Live III A76 **16-17 % at Normal** in every case (clean, modulated, driven, self-oscillating); **High is 80-95 %: not usable on the device** (labelled "High (heavy)"). Assumption: 0 dBFS = 1 V at the oscillator output. The filter is not checked here against a hardware measurement; CA-72's own validation (its docs, calibration to a hardware reference) applies to the circuit.

**Ladder quality tiers (update):** the CA-72 has three paths (Potato 2x, High Fidelity 4x, No Compromises). The plugin's old High (4x, full-length resampler filters, Newton to 1e-10) cost 80-95 % of an A76. A middle tier, **Potato's numerics (bias table, plain tanh pairs, Newton to 1e-4) and sparse halfbands at 4x**, differs from that path by -90 to -98 dB on clean, resonant, driven and bright material (`tests/ladder_quality.cpp`; the self-oscillating case is chaotic and not comparable) and costs **27.5 % of an A76** (about a third of the old High). The plugin's High is now that tier; Normal is Potato at 2x (16-17 %). The full-fidelity path is no longer offered.
