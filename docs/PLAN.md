# The pedal series: plan (started 2026-12-01)

One repo, one plugin per pedal, all built the way BBD-104 was (see `pedals/bbd104/docs/HANDOFF.md`): a circuit model in the
Lemus manner from the service schematic (netlists or nodal equations of the real parts, trapezoidal rule, Newton on the
nonlinear parts, 2x oversampling), the MPC Plugin SDK framework, a native TUI skin in the same black-face / oak-cheek look
(shared parts, existing CA-72 pictures, Blender only for the case), factory presets from the owner's manual's setups, 64
user presets with the drawn keyboard, a beta identity, offline tests first, then the Live III.

Source documents (the user's): `~/roms/moog/`, rendered pages and text in `~/moog-pedals-ref/` (not in the repo).
The two Moog modular manuals there are scans of the modular system, not pedals: out of scope.

## The pedals

| Folder | Plugin | After | Circuit (what gets modelled) | Panel |
|---|---|---|---|---|
| `pedals/bbd104` | BBD-104 | MF-104 / MF-104M analog delay | done, on the Live III | |
| `pedals/lpf101` | LPF-101 | MF-101 lowpass filter (11-320C, 2003) | TL072 DRIVE stage; 4-stage transistor ladder (LM3086 x 3), its resonance OTA (LM13700) with C11 coupling; 2-pole tap via U11A; envelope follower (LM324 full-wave rectifier, FAST/SMOOTH peak detector, 3080 AMOUNT VCA into the expo converter); LM13700 MIX crossfade (Q3/Q4), bypass = all dry through the VCA (DRIVE stays active, as the manual says) | DRIVE, CUTOFF (15 Hz - 12 kHz, printed in Hz), RESONANCE, AMOUNT, MIX, SMOOTH/FAST, 2-POLE/4-POLE, BYPASS |
| `pedals/phs103` | PHS-103 | MF-103 12-stage phaser (11-340B, 2003) | TL072 DRIVE stage; 12 OTA all-pass stages (LM13700 x 6 + MPQ3906 expo arrays), 6/12 switch (4053), RESONANCE feedback, LFO (0.01-250 Hz, LO/HI), AUDIO and AUX (complementary) outputs, OUTPUT LEVEL | DRIVE, OUTPUT, RATE, AMOUNT, SWEEP, RESONANCE, LO/HI, 6/12, BYPASS; stereo = AUDIO left / AUX right as an option |
| `pedals/mrf105` | MRF-105 | MF-105 MuRF (BRD-10-011-480/485, 2004-05) | input VCA; 8 multiple-feedback band-pass filters (LM837, per-filter caps from the scanned analog sheets) with the 70 kHz SHIFT switching (CD4066 duty cycle = average conductance), 8 BC850 VCAs, odd/even output sums, direct VCA; the pattern sequencer re-created from the manual (24 patterns, Appendix A, ENVELOPE morph, RATE, TAP, Bank B LFO) | 8 level sliders, PATTERN (12) + BANK A/B, ENVELOPE, RATE, MIX, DRIVE, OUTPUT, TAP, BYPASS; tempo sync to the MPC |

Names are placeholders in BBD-104's pattern (function + number); uids `L101`/`L10B`, `P103`/`P10B`, `M105`/`M10B` (release/beta).
No Moog marks anywhere (README trademark note only).

## Order and steps

1. **Restructure** (done 2026-12-01): `common/src` (Lemus DK solver, oversampler, user presets), `common/skin` (Model-72's art
   library `make_skin.py`, the series' panel parts `parts.py`, CA-72 assets), `tools/` (parameter and skin generators take
   `PEDAL_DIR`), `pedals/<slug>/` (pedal.sh, plugin.json, src, vst, skin/tabs.py, tests, docs), `./build.sh <pedal> [beta|profile|test]`.
   BBD-104 unchanged: tests pass, skin byte-identical, folder validates.
2. **Shared front end**: `common/src/pedal_plugin.h`, the BBD-104 front end made generic (parameters, settle, pending bits,
   presets as programs, keyboard, worker, profile build, dispatcher); each pedal supplies its engine, `toEngine`, readouts,
   MIDI map. `common/src/pedal_dsp.h`: ftanh, knee, rails, tapers, one-poles, Sallen-Key biquads, the parameterised DRIVE
   stage (netlist + Newton), noise, the 2x oversampler. BBD-104 keeps its own copy until a compare test shows the shared
   one is identical.
3. **LPF-101** (first: simplest, most reuse): engine + tests (cutoff calibration against the panel legend, self-oscillation
   above RESONANCE 8, 2/4-pole slopes, envelope timing FAST/SMOOTH, bypass, CPU), front end, presets (the manual's six setups),
   skin, host test, Live III.
4. **PHS-103**: engine (OTA all-pass ladder, LFO), tests (notch positions vs the manual's figures, 6/12, AUX complementary),
   front end, presets, skin, Live III. LFO SYNC to the MPC tempo as on BBD-104.
5. **MRF-105**: transcribe the 8 filters' parts from the scanned sheets and the 24 patterns from the manual's Appendix A,
   engine + sequencer (host-synced, tap), tests, front end, presets, skin (sliders), Live III.
6. Then: Force for all four, release (one GitHub repo, one tag per plugin, catalog entries).

## Estimates to check (the models are from the schematics, not recordings)

- LPF-101: the resonance coupling (C11) corner, the envelope's AMOUNT scale (manual: up to five octaves), the OTA levels
  (from the schematic's test-condition waveforms: 75 mV p-p into the MIX VCA), the dry path's level against the filtered one
  (balanced here; the test voltages suggest the hardware's dry path is quieter).
