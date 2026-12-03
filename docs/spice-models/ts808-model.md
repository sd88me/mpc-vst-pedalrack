# Overdrive: Tube Screamer style pedal (2026-11-28)

User: "Move on" after the LA-2A (next model on the roadmap; the TS-808 first).

## TONE stage fixed 2026-12-03

Until then `src/ts808_net.h` had the TONE pot in the feedback path (a misreading of the trace). It now has it as drawn: the 20K pot **between op-amp 2's + and - inputs**
(+ = the 1K / .22u node, - = the 1K feedback from the output), wiper to .22u + 220 to ground. The output stage (low-pass to output) is **within 0.1 dB of an ngspice
netlist transcribed separately from the drawing**, 100 Hz - 8 kHz at TONE 0 / .5 / .75 / 1. Output stage alone at LEVEL 0.5, dB:

| TONE | 100 | 200 | 720 | 1k | 2k | 4k | 8k |
|---|---|---|---|---|---|---|---|
| 0 | -8.0 | -8.8 | -14.3 | -16.5 | -21.4 | -25.6 | -29.5 |
| 0.5 | -7.8 | -8.0 | -10.0 | -11.4 | -15.7 | -21.1 | -27.0 |
| 0.75 | -7.5 | -7.4 | -9.2 | -10.6 | -14.9 | -20.4 | -26.3 |
| 1 | -7.7 | -7.5 | -6.6 | -6.3 | -6.8 | -9.1 | -13.5 |

With a **linear** pot the change sits mostly at the two ends (the last quarter still adds about 11 dB at 4 kHz; .5 to .75 adds under 1 dB). The trace marks the pot
**20KG**, a special taper whose law is in none of the sources here: not modelled.

## Source and its limits
Only a hobbyist trace exists: Steve Cerutti's "Tube Screamer TS-808" drawing (`private/schematics/refs_2026-11-27/ts-808.jpg` and `ts808_orig_p1.jpg`; the synthxl and GGG copies are the same drawing). **Not a maker's schematic** (an exception to the Lemus rule, allowed by the user's "use the best alternative when sources run out"). Values read from the drawing: input .02u / 1K / 510K, Q1 2SC1815 follower with 10K emitter, 1u + 10K into the op-amp's + input; JRC4558 stage with 4.7K + .047u to ground, feedback 51K + 500K DRIVE pot in parallel with two 1N914 (anti-parallel) and 51 pF; output 1K, 10K, .22u (a low-pass to the second op-amp's + input); TONE stage: second op-amp, 1K, 20K pot, 220 + .22u; 1u, 1K, LEVEL B100K, .1u, Q3 follower (510K bias, 10K emitter), 100 + 10u, 10K load. The bypass (FET switching) part is not modelled.

## Model (`src/ts808_net.h`)
Two exact parts (the op-amp's output is an ideal buffer, so they do not load each other):
- **A, lin::NLEngine:** input network, Q1 small-signal (0.385 mA, beta 300), op-amp 1 (gain 1e5, GBW 3 MHz) with the diode pair as two diode ports in the feedback loop (1N4148-class IS 2.52e-9, N 1.752, as the FET limiter's diodes). Rebuilt on DRIVE (state kept).
- **B, lin::Engine:** the low-pass, op-amp 2 with the TONE pot between its inputs (above), LEVEL, Q3 small-signal, output network into 10K. Rebuilt on TONE / LEVEL.
DRIVE is a 500K **audio** taper as the drawing says (500KA); LEVEL is linear (B100K).

## Checks (`tests/ts808_check.cpp`, `tests/plugin_check_ts808.cpp`)
- Op-amp stage gain at 1 kHz against 1 + (51K + Rd) / (4.7K + 1/jwC): 9.45 / 13.65 / 17.83 / 54.0 / 85.8 against 9.63 / 13.94 / 18.26 / 57.1 / 95.9 at DRIVE 0 / .25 / .5 / .75 / 1 (2-5 % under the formula up to DRIVE .75, 11 % under at full: put down to the input network's loss and the finite open-loop gain).
- Plugin (after the TONE fix): DRIVE 5, TONE 5, LEVEL 5: -14 dBFS in gives -16.5 dBFS out (-24 -> -19.9, -6 -> -13.9), THD 6-9 %. TONE 0 to 10 at -34 dBFS: +1.3 dB at 200 Hz, +10.2 at 1 kHz, +16.4 at 4 kHz. LEVEL spans 100 dB. **No measured response of a real unit to compare.**
- CPU (PC, stereo): Eco 2.4 %, Normal (2x) 5.0 %, High (4x) 10.1 %. **Live III A76 (stereo, 2026-11-28): Eco 4.7 %, Normal 9.7 % (10.1 % driven), High 19.9 %** (`tests/plugin_bench_ts808.cpp`; measured before the TONE fix, not repeated: the same linear stage size).
- host_sim 20 / 20 for the single and both racks.

## Placeholders / open
- Q1, Q3 operating points assumed from the bias network (4.5 V reference, 10K emitters), not measured; the real 2SC1815 beta and the supply sag.
- JRC4558 gain, GBW and the output swing (no rail limit in the model; the diodes keep op-amp 1 below about 1 V, op-amp 2 is linear at the levels seen).
- Diode type: the drawing says 1N914, the usual TS-808 part is a matched pair; the model uses the same IS / N as the FET limiter's diodes.
- Input source impedance (a guitar pickup) is not modelled: the input is an ideal source.
- Needed to say "like a TS": a measured frequency response of a real unit (the mid hump near 720 Hz comes from the 1K / .22u low-pass plus the 4.7K / .047u leg: not yet plotted against anything).

## Plugin and rack
"Overdrive Beta" uid OvDB (`plugin-ts808/`): INPUT, OUTPUT (dB), DRIVE, TONE, LEVEL (0-10), Quality. 0 dBFS in = 0.5 V peak, out = 1 V peak. Flavour Rack module 15 (green plate, DRIVE / TONE / LEVEL), chain MIX available.
