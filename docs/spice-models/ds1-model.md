# Distortion: DS-1 style pedal (2026-11-26)

User request (2026-11-26): "add to the list famous distortion and overdrive pedals like boss ds1 and any others" (docs/ROADMAP.md); built first.

## Source
P. Schmidt's redrawn schematic "BOSS DS-1 Distortion" (made-in-Japan version, TA7136; traced from a unit), from the thermionic-studios.com wiki
(private/schematics/ds1/ds1_mij.png; the later dual-op-amp version ds1_later.png kept for reference). Not the maker's service notes (to find).
Netlist: netlists/ds1.cir (full reading in its header).

## Reading notes
- The redraw's + / - marks at IC1 give positive feedback as drawn; the only sane reading (and the classic description) is signal + 100K bias on +,
  feedback from the DIST wiper through 100K on -: non-inverting, gain 1 + R_upper / (R_lower + 4K7 + 1/sC) = 1 to ~22 (DIST is linear: most of the
  change near the top).
- SPICE trap found: "1M" is one milliohm (mega = MEG); R17 had tied Q3's base to the reference.

## Real-time split (src/ds1_net.h), all exact couplings
A1 (lin) input + Q1 small-signal -> A2 (dk) Q2 booster behind Q1's 80 R -> B (lin) op-amp stage (transconductance + 10 Hz pole + ideal buffer), limit
after the loop (linear to 90 % of 3.5 V, then a knee) -> C1 (dk) 2K2 / 0.47u / diode pair / tone / LEVEL to Q3's base (198K load) -> x 0.879 (Q3 + output
network, ngspice). The followers are linear at these levels (split vs all-DK: 0.3 % / 0.1 points).

## Checks (tests/ds1_check.cpp vs sim/ds1_ref.py, matched devices)
Output level within 2.5 %, THD within 0-7 points at DIST 0 / 0.5 / 1 and 0.01 / 0.1 / 0.5 V peak; the worst at full DIST, 0.5 V (op-amp recovery detail).
The ngspice op-amp macro needed an internal clamp: without it the pole node winds up to ~1e5 V in saturation (unphysical recovery).
Small signal at 1 kHz: +17 / +23 / +44 dB at DIST 0 / 0.5 / 1. Never clean at guitar level: 51 / 59 / 65 % THD at 0.1 V peak (the booster alone clips).
Plugin (tests/plugin_check_ds1.cpp): -5.94 / -5.80 / -5.78 dBFS out at -14 dBFS in (engine -5.9 / -5.8 / -5.8); TONE 0 dark, 10 bright.
Live III A76 CPU (stereo), after the 2026-11-26 optimisation below: Eco 8.6 %, Normal 16.0 % (19.1 % driven), High 29.7 % (first build: 27 / 48 / 90 %).

## Placeholders
TA7136 (gain 1e5, 1 MHz GBW, +-3.5 V limit), clipping diode type (1N4148 model; the pedal's 1S2473 to come), 2SC2240 / 2SC732 (generic NPN).

## CPU optimisation (2026-11-26, user: "can we improve the cpu usage of the ds-1?")
Same output (plugin checks unchanged to 0.01 dB / 0.1 THD points; split vs reference engine 4e-9):
1. The followers Q1 / Q3 linear (stageA1, kQ3Gain): 48 -> 31 % Normal.
2. The 4.5 V reference network removed from the DK parts (an AC ground; it only set coupling caps' DC); the diode pair one element
   (dk::Circuit::Dpair, type 3: I = IS (e^x - e^-x)), so the clipper is a scalar solve. Found on the way: neither engine supported a control
   voltage referenced to ground (read xl[-1]); fixed in dk_circuit.h / dk_fast.h (no change for existing circuits, which never had one).
3. dk::FastEngineT::setFastV (opt-in): closed-form 1x1 / 2x2 voltage-space Newton started from a linear prediction, no re-evaluation at the end;
   setVTol(1e-6, 1e-7) (was a fixed 1e-9 relative: -100 dB error at 1e-6). 31 -> 16 % Normal.
