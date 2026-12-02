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
| `pedals/rodent308` | RODENT-308 | ProCo RAT (1984 White Face, LM308), via Lemus `machines/rat` | Lemus's whole-circuit DK model, ported as is (`pedal.cpp`, `unit.cpp`, `devices.h` from lemus 65f2da7; it builds on our `common/src/lemus` solver bit-identically): input network, LM308 macromodel (30 pF slew/GBW), DISTORTION legs, 1N914 clippers, FILTER, 2N5458 follower, VOLUME; the Captured calibration | DISTORTION, FILTER, VOLUME, BYPASS; INPUT trim; QUALITY (8x/4x/2x); MONO/STEREO |
| `pedals/frq107` | FRQ-107 | MF-107 FreqBox (2006) | from `Moog-MF-107-Schematic.pdf` (3 sheets, scans): DRIVE stage, the VCO (expo converter, saw core, WAVEFORM morph), hard sync from the input's zero crossings, FM from the input (FM AMOUNT), envelope follower (ENV AMOUNT) on the VCO's pitch, the input envelope on the VCO's VCA, MIX, OUTPUT | DRIVE, FREQ, WAVEFORM, FM AMOUNT, ENV AMOUNT, MIX, OUTPUT, SYNC on/off, BYPASS; FREQ from MIDI notes as an option |
| `pedals/cfx108` | CFX-108 | MF-108M Cluster Flux (2010) | from `Moog-MF-108m-Schematics.pdf` (9 sheets): DRIVE, the short BBD line (dual range: chorus / flange, BBD-104's BBD model and compander reused), FEEDBACK (+/-), the multi-wave LFO (sine, triangle, square, saw, ramp, S&H, smooth random...), MIX, OUTPUT; LFO sync to the MPC tempo (the M's MIDI clock) | TIME, FEEDBACK, MIX, LFO RATE, LFO AMOUNT, WAVEFORM, RANGE (chorus/flange), DRIVE, OUTPUT, BYPASS, SYNC |

Names are placeholders in BBD-104's pattern (function + number); uids `L101`/`L10B`, `P103`/`P10B`, `M105`/`M10B`, `R308`/`R30B`, `F107`/`F10B`, `C108`/`C10B` (release/beta).
RODENT-308 is not a Moog: it joins the rack as a pedal of the same kind (the user's choice, 2026-12-02); no ProCo or RAT marks either.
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
6. **RODENT-308** (2026-12-02, next): vendor the RAT core into `pedals/rodent308/src/rat/`, Lemus's tests as engine tests
   (golden renders from its tools), QUALITY for the Live III's CPU (x86: 9 % mono, 18 % stereo at 8x), front end, presets, skin.
7. **CFX-108**: transcribe the 9 sheets; BBD-104's BBD and compander as shared code (`common/src/bbd*`) once a compare test
   shows BBD-104 unchanged; the LFO shapes from the manual; MIDI clock = the MPC's tempo.
8. **FRQ-107**: transcribe the 3 sheets; the sync oscillator band-limited (PolyBLEP / minBLEP on the reset), FM through the expo
   converter, tests (sync locks to the input's period, FM depth, envelope).
9. Then: Force for all seven, release (one GitHub repo, one tag per plugin, catalog entries).

## Status (2026-12-02)

- **LPF-101**: engine, front end (shared `common/src/pedal_plugin.h`), 15 presets, skin (FILTER, SETUP, PRESETS) done; engine
  test 37, host test 103 + threads, host_sim PASS; release and beta folders validate. 4-POLE -12.0 dB at the cutoff at every
  setting, 2-POLE -6.0, self-oscillation on the cutoff. Cost offline (quiet machine): 3.7 % of an x86 core stereo, 2.3 % mono
  (BBD-104: 0.9 %): roughly 9 % / 6 % of a Live III core expected; measure with `./build.sh lpf101 profile`.
- **PHS-103**: engine, front end, 15 presets, skin (PHASER, SETUP, PRESETS) done; engine test 13, host test 98 + threads,
  host_sim PASS; folders validate. Notches 299 / 1096 / 4024 Hz at SWEEP 5 (theory 295 / 1100 / 4105). Cost: 1.9 % (6 stages,
  mono) to 3.6 % (12 stages, resonance) of an x86 core; 12 stages stereo hard-driven ~13 %.
- Not yet on a device: the Live III was unreachable on 2026-12-02. Install the betas (`./build.sh <pedal> beta`) like BBD-104's.
- **MRF-105**: engine + animation, front end (TAP), 18 presets, skin (FILTERS with eight faders, ANIMATION, SETUP, PRESETS)
  done; engine test 20, host test 117 + threads, host_sim PASS; folders validate. Filter centres from the scanned parts
  203 / 306 / 458 / 693 / 1040 / 1563 / 2344 / 3489 Hz (legend 200 ... 3.4k); SHIFT x1.36; 1 % of an x86 core. The 24 patterns
  are read from the manual's vector drawings by `pedals/mrf105/tools/extract_patterns.py` (needs the user's PDF) into
  `src/patterns.h`. The skin's faders are the ivory rocker cap in a slot (`parts.fader`, the `strip` control kind).
- Shared code added: `common/src/pedal_dsp.h`, `common/src/pedal_plugin.h`, `common/tests/host_harness.h`; the skin library
  draws the browser tile from each pedal's first tab (`tabs.TILE_BOX`). BBD-104 still uses its own front end and DSP copy.

- **RODENT-308** (was OPD-308; 2026-12-02): Lemus's RAT core vendored (pedals/rodent308/src/rat/), QUALITY x8/x4/x2,
  lockstep, MONO, sleep, true bypass; 14 presets; the PEDAL page is the real 1984 White Face top from Lemus's panel
  measurements (the user's choice for this pedal only). engine test OK, host 97 + threads, host_sim PASS. Live III, measured
  standalone per channel at x4: A55 22 %, A76 5.9 % (x8: 39 / 10.5 %, x2: 15 / 4.3 %).
- **CFX-108** (2026-12-02): engine from sheets 1-3 (drive, feedback summing with the zener limit, input / output Chebyshev
  filters, MN3009 / + MN3007 chains, the mix VCAs and the R OUT configurations), the MCU's functions from the manual (TIME
  laws, LFO 0.05-50 Hz in 7 waves, TAP, SYNC, MIDI notes as tuned combs, the x2-x8 multiplier); 15 presets (the manual's 7
  setups + 8); skin (FLUX, SETUP, PRESETS). Ranges measured from an impulse: FLANGE 0.64-10.07 ms, CHORUS 5.01-50.09 ms;
  oscillation from 4 divisions either side; negative feedback rings an octave down. engine test OK, host 105 + threads,
  host_sim PASS. Live III standalone: A55 5.1 %, A76 1.5 %.
- **FRQ-107** (2026-12-02): engine from the 3 sheets (drive, the envelope follower with its two-speed release and gate, the
  sync detector: limiter + 271 Hz Sallen-Key + comparator, the expo VCO with ENV / FM through their OTAs, a reset core
  band-limited with polyBLEP, the waveshaper's triangle -> saw -> square -> pulse from the manual, the VCO's VCA, the mix
  into R9 / C6); 15 presets (the manual's 8 setups + 7); skin (VCO, SETUP, PRESETS). FREQ 25 Hz - 1.6 kHz exactly; the
  free-running pitch heard at the output within 0.1 %; SYNC: periodicity 1.000 at the input's period, one pulse a cycle
  with a strong 2nd harmonic; the gate silences the VCO. engine test OK, host 99 + threads, host_sim PASS. Live III
  standalone: A55 5.1 %, A76 1.5 %.
- The shared front end now applies the knobs before the block's MIDI (a note and a knob move in one block: the note wins).

## Cost on the Live III (2026-12-02)

Each engine run standalone over ssh, pinned with taskset, 4 s of different left / right input at 48 kHz (the build's flags,
-mcpu=cortex-a55). BBD-104's A76 figure equals the 2.5 % measured inside MPC with the profile build, so MPC's audio thread
appears to run on the A76 cores: plan with that column.

| Pedal | Setting | A55 (1.8 GHz) | A76 (2.4 GHz) |
|---|---|---|---|
| BBD-104 | feedback 6, LFO 3 | 9.1 % | 2.5 % |
| LPF-101 | STEREO / MONO, resonance 7 | 18.9 / 10.7 % | 6.1 / 3.6 % |
| PHS-103 | 6 stages / 12 res 7 / 12 STEREO res 7 | 9.1 / 13.2 / 24.6 % | 3.3 / 5.1 / 9.7 % |
| MRF-105 | MONO or STEREO | 6.8 % | 1.6 % |
| RODENT-308 | x8 / x4 / x2, per channel | 39 / 22 / 15 % | 10.5 / 5.9 / 4.3 % |
| CFX-108 | FLANGE or CHORUS | 5.1 % | 1.5 % |
| FRQ-107 | ENV 3, FM 3 | 5.1 % | 1.5 % |

## Estimates to check (the models are from the schematics, not recordings)

- LPF-101: the resonance coupling (C11) corner, the envelope's AMOUNT scale (manual: up to five octaves), the OTA levels
  (from the schematic's test-condition waveforms: 75 mV p-p into the MIX VCA), the dry path's level against the filtered one
  (balanced here; the test voltages suggest the hardware's dry path is quieter).
- PHS-103: the level into the first stage (how hard DRIVE saturates the stages), RESONANCE's top loop gain (0.82), the DRIVE
  stage's gain network (read as 1 + P1 / 10k), the LFO's reach (AMOUNT 10 = +-3 octaves, "the full sweep range").
- MRF-105: RATE's range (0.25-25 steps/s: the manual gives none), the ENVELOPE shapes between the manual's five described
  points, Bank B's LFO speed (one cycle per pattern loop, LFO/SWEEP x0.25..x4: "the rate is determined by the pattern"), the
  input amplifier's gain range (1-10), the VCA's soft limit, the filtered sum's level (calibrated to unity broadband).
- CFX-108: the TIME law (exponential between the manual's ends; the firmware's own law unknown), LFO AMOUNT's reach (10 =
  the whole range), the loop gain's calibration (unity 4 divisions from mid, from the manual), the BBDs' input swing (3 V),
  the noise level (no compander: -76 dB under 1 V), the zener limiter's knee.
- RODENT-308: Lemus's own (its docs/model.md); the INPUT level convention (0 dBFS = +4 dBu) is Lemus's.
- FRQ-107: the 1.06 kHz pole at the mix node (R9 100k || C6 1500p, read twice off the schematic) darkens the dry too when
  the effect is on: check by ear against a unit; the waveshaper's morph (behavioural, from the manual's order); FM AMOUNT's
  reach (4 octaves at U11-B's saturation); the VCO's level against the dry (calibrated equal at a 1 V input); the gate's
  threshold (the P8 trim); ENV AMOUNT's OTA saturating near 0.4 V of envelope (from R81 / R80).
