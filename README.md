# SD88ME Pedal Rack

Twelve circuit-modelled effects pedals and filters for the MPC's built-in plugin host. Each one is modelled from its schematic and service manual, and has a native MPC screen, Q-Links, factory presets from the original manual, and user presets, all as MPC preset files.

| Pedal | Modelled on | Effect |
|---|---|---|
| [Analog Delay BBD-104](#analog-delay-bbd-104) | Moog MF-104 | Bucket-brigade analog delay, 40–800 ms |
| [Lowpass Filter LPF-101](#lowpass-filter-lpf-101) | Moog MF-101 | Transistor-ladder lowpass filter with envelope follower |
| [Phaser PHS-103](#phaser-phs-103) | Moog MF-103 | 6/12-stage OTA phaser |
| [Filter Array MRF-105](#filter-array-mrf-105) | Moog MF-105 MuRF | 8-band resonant filter array with animation patterns |
| [Sync Oscillator FRQ-107](#sync-oscillator-frq-107) | Moog MF-107 FreqBox | VCO hard-synced and frequency-modulated by your playing |
| [Chorus Flanger CFX-108](#chorus-flanger-cfx-108) | Moog MF-108M Cluster Flux | Bucket-brigade chorus / flanger |
| [Distortion GNAW-308](#distortion-gnaw-308) | 1984 ProCo RAT | Op-amp distortion |
| [Distortion DST-1](#distortion-dst-1) | 1978 Boss DS-1 | Compact distortion: booster, op-amp stage, silicon clipping |
| [Overdrive TS808](#overdrive-ts808) | 1979 Ibanez TS808 Tube Screamer | Op-amp overdrive with the diode pair in its feedback |
| [Filter VCF-PROFIT](#filter-vcf-profit) | Sequential Prophet-5 (rev 1/2 and rev 3) | Four-pole OTA lowpass filter, two chips |
| [Filter VCF-101](#filter-vcf-101) | Roland SH-101 | Four-pole IR3109 filter |
| [Filter VCF-JUNO](#filter-vcf-juno) | Roland Juno-6 / Juno-106 | Four-pole OTA filter with the Juno resonance and HPF |

In the MPC's plugin list each pedal appears with what it is first, then its model: **Analog Delay BBD-104**, **Lowpass Filter LPF-101**, **Phaser PHS-103**, **Filter Array MRF-105**, **Sync Oscillator FRQ-107**, **Chorus Flanger CFX-108**, **Distortion GNAW-308**, **Distortion DST-1**, **Overdrive TS808**, **Filter VCF-PROFIT**, **Filter VCF-101** and **Filter VCF-JUNO**. (The plugin folder is named after it, `sd88me - VST - <name>`, as the MPC needs; a pedal's user presets are in `MPC Documents/Plugin Presets/Insert Effects/<that folder>/`, so move them across when you update from 1.0.0.)

The pedals are also in the Open MPC catalog as the **Analog Pedal Series** (Analog Delay BBD-104 to Overdrive TS808, nine in all), and on the [SD88ME site](https://sd88me.github.io/#analog-pedals).

The originals are vintage units and are referred to by their model numbers, as they commonly are. Those names belong to their owners; there is no affiliation, and the panels carry no maker's logo.

Version 1.0.1. The screenshots of BBD-104, LPF-101, PHS-103, MRF-105, FRQ-107 and CFX-108 are captures from an MPC Live III; those of GNAW-308, DST-1, TS808 and the filters are drawn offline from the same skin. What has been run on a device is listed in [tested.json](tested.json). Runs on MPC OS 3.10.1 and later with External Plugin Support on: MPC Live III, XL and other 64-bit units, and the 32-bit MPC X, Live, Live II, One, Key and Force. On MPC OS 3.9 the plugins can be added by hand (see [Install](#install)).

---

## Features

- **Circuit models, not approximations.** The analog stages are the real parts (op amps, transistors, diodes, OTAs, bucket-brigade chips) built as netlists. They are solved every sample the way [Lemus](https://github.com/lemus-dev/lemus) solves its machines: trapezoidal discretisation, the nodal DK method, and Newton on the nonlinear parts. Saturation, self-oscillation and the breathing of the compander come out of the circuit, not out of a preset curve.
- **Real-world character always on.** Hiss, clock drift and part tolerances are part of the sound, as on the hardware.
- **True bypass.** With BYPASS on, the signal comes out bit for bit as it went in, and the circuit sleeps to save CPU. LPF-101 is the exception: like the hardware, its dry signal still passes the DRIVE stage.
- **The manuals' own sounds.** Each pedal's factory presets include the setups printed in its original manual, plus more for drums, synths and bass.
- **MPC preset files.** Factory and user presets are `.xpl` files that the MPC's own preset browser lists and loads. Save and name up to 64 user presets on the PRESETS page, or with the MPC's save icon. They are shared by every project and instance of that pedal.
- **MPC integration.** Q-Links in groups matching the panel, readouts in real units (ms, Hz, dB), tempo sync to the MPC's clock where the hardware has an LFO, tap tempo, and MIDI notes where the hardware has a pitch input.
- **Light on CPU.** One instance costs 1.5–6 % of a Live III core in its default setting (see [CPU](#cpu)).

---

## Using the pedals

Load a pedal as an insert effect on a track, a program, a submix or the master (**FX Select > External plugins > sd88me**). Each pedal opens on its main page. A tab bar along the bottom leads to its other pages and to **PRESETS**.

- **Knobs** turn by dragging on the screen or with the Q-Links. The printed scale is the hardware's 0–10; the readout below the knob shows the real value.
- **Footswitches** at the bottom are tapped like the real ones: **BYPASS** on every pedal, plus **TAP TEMPO** where the hardware has it. The lamp above shows the state.
- **Q-Links**: each page's controls are in groups of four, outlined on the screen in the order the Q-Links take them.

### Presets

Every preset is an MPC preset file (`.xpl`), so the pedals work with the MPC's own preset browser as well as their own buttons.

- **Factory presets** ship in the plugin folder's `Presets/` folder: `000-Init`, then a **Factory** folder with the manual's setups and the rest.
- **Picking a preset:** use the MPC's **PRESET** menu at the top of the plugin screen. It lists the factory presets, then up to 64 user presets (U01–U64, by name).
- **Saving:** go to the **PRESETS** page and press **+ SAVE PRESET**. Type a name on the keyboard and press **ENTER**. The sound is saved as `<name>.xpl` in the MPC's user-preset folder, `MPC Documents/Plugin Presets/Insert Effects/sd88me - VST - <Name>/`, replacing a preset of the same name. The MPC's own save icon saves to the same folder, and those presets appear in the list too. GNAW-308 and TS808 have **+ SAVE** and **- DELETE** on their main page instead, and a NOTES page in place of SETUP and PRESETS.
- **In the MPC's picker:** each user preset is also copied into the plugin's `Presets/` folder as `100-User-<name>.xpl`, so it shows in a **User** folder after the factory presets.
- **Deleting:** pick a user preset, then press **− DELETE PRESET**. Its file and its copy are removed.
- **What a preset holds:** picked from the PRESET menu, a preset sets the sound only. OUTPUT level, BYPASS, routing, channels and quality, and the sync and MIDI switches stay as they are. Each pedal's PRESETS page lists what its presets hold. A preset loaded from the MPC's own browser restores the whole plugin state.
- **From version 0.1 betas:** user presets kept in the old `<pedal>-presets.dat` are moved to preset files the first time the pedal loads, and the old file is renamed `.dat.moved`.

### Tempo sync and tap tempo

Where a pedal has an LFO or a step clock (BBD-104, PHS-103, MRF-105, CFX-108), turn **SYNC** on to follow the MPC's tempo and song position at the chosen division. **TAP TEMPO** takes the rate from three taps; turning the RATE knob gives control back to the knob. The RATE readout shows `SYNC 1/4` or `TAP 2.00 Hz` while either is in charge.

---

## Analog Delay BBD-104

![BBD-104](docs/screenshots/bbd104.png)

An analog delay built around two MN3005 bucket-brigade chips (8192 stages) clocked by a voltage-controlled oscillator, with a 2:1 compander around the line. The tone darkens and the noise breathes as on the hardware, and the repeats bend in pitch when you move TIME, as a real clocked line does.

**DELAY page**

| Control | What it does |
|---|---|
| TIME | Delay time: 40–400 ms on SHORT, 80–800 ms on LONG. The readout shows milliseconds. |
| RANGE | SHORT (brighter, ~3 kHz bandwidth) or LONG (darker, ~1.7 kHz). |
| FEEDBACK | Repeats. Unity is near 8; above it the delay runs away into self-oscillation. |
| DRIVE | Input gain into the circuit, up to about 31 dB. Grit and compression. |
| OUTPUT LEVEL | Final level. |
| MIX | Dry to wet. |
| LFO WAVE | Sine, triangle, square, saw, ramp, sample & hold, smooth S&H. |
| LFO RATE | 0.05–50 Hz. |
| LFO AMOUNT | Modulation depth. The TIME range narrows as AMOUNT grows, as on the hardware. |
| TAP TEMPO | Three taps set the delay time, or the LFO (choose on the SYNC page). |
| BYPASS / SPILLOVER | With SPILLOVER on, the delay rings out after you bypass. |

**SYNC page:** TIME SYNC and LFO SYNC to the MPC's tempo, each with its own division. TAP sets TIME or LFO. **OUTPUTS**: MIX (the mix on both sides) or SPLIT (the mix on the left, the delay alone on the right, like the hardware's two output jacks).

**MIDI:** the MF-104M's controller numbers. 7/39 OUTPUT, 12/44 TIME, 13/45 FEEDBACK, 14/46 MIX, 15/47 RATE and 16/48 AMOUNT (14-bit pairs); 102 WAVE, 86 RANGE, 80 BYPASS.

**Factory presets (20)**, including the manual's Stretching Tape, Vibrolay, Stair Stepper and Square Root.

---

## Lowpass Filter LPF-101

![LPF-101](docs/screenshots/lpf101.png)

The Moog transistor-ladder lowpass filter with an envelope follower that opens it as you play: wah, auto-filter, resonant sweeps, and a filter that sings by itself at high resonance.

| Control | What it does |
|---|---|
| CUTOFF | 15 Hz to 12 kHz, an octave per division. |
| RESONANCE | Emphasis at the cutoff. Past 8 the filter sings at the cutoff frequency. |
| ENV AMOUNT | How far your playing opens the filter, up to five octaves. |
| ENVELOPE | FAST (drums, picking) or SMOOTH (chords, pads). |
| MODE | 2-POLE (brighter, 12 dB/oct) or 4-POLE (the classic 24 dB/oct). |
| DRIVE | Input gain into the ladder. |
| MIX | Dry to filtered. |
| OUTPUT | Level, −24 to +12 dB. |
| BYPASS | As on the hardware, the dry signal still passes the DRIVE stage. |
| CHANNELS (SETUP) | STEREO: a filter per side (twice the CPU). MONO: left and right summed through one filter. |

**Factory presets (15):** Init, Lowpass Wah, Stronger Wah, Hyper-Punch, Screaming Wah, Tuba-Wah, Overdrive Wah, Talking Lead, Synth Drums, Whistling Drums, Dark Lowpass, Bright 2-Pole, Fat Half Mix, Drone at 500 Hz, Sub Thump.

---

## Phaser PHS-103

![PHS-103](docs/screenshots/phs103.png)

An OTA phaser with 6 or 12 stages, an LFO from a slow 0.01 Hz drift up to 250 Hz ring-modulator territory, and the hardware's AUDIO and AUX outputs.

| Control | What it does |
|---|---|
| LFO RATE | Sweep speed: 0.01–2.5 Hz on LO, 1–250 Hz on HI. |
| LFO RANGE | LO or HI. |
| LFO AMOUNT | How far the LFO sweeps the notches, up to ±3 octaves. |
| SWEEP | The notches' centre position (with AMOUNT at 0, a fixed comb). |
| RESONANCE | Feedback: deeper, ringing notches. |
| STAGES | 6-STAGE (gentle, three notches) or 12-STAGE (deep, six notches). |
| DRIVE | Input gain. |
| OUTPUT LEVEL | Final level. |
| OUTPUTS (SETUP) | AUDIO: the phaser's notches. AUX: the opposite, peaks where AUDIO has notches. AUDIO \| AUX: AUDIO left, AUX right, which swirls like a rotating speaker. STEREO: two circuits sharing one LFO (twice the CPU). |
| LFO SYNC / DIVISION (SETUP) | The LFO follows the MPC's tempo and song position. |

**Factory presets (15):** Init, Deep Phaser, Rotating Speaker, Fast Rotor, Phase-Wah, RingMod Phase, Slow Swoosh, Classic Six, Vibrato Phase, Swirl Stereo, Comb Static, Dual Stereo Sweep, Hollow Aux, Driven Phaser, Bar Sync Sweep.

---

## Filter Array MRF-105

![MRF-105](docs/screenshots/mrf105.png)

Eight resonant band-pass filters from 200 Hz to 3.4 kHz, opened in rhythm by a step sequencer playing one of 24 animation patterns. The result ranges from a static formant filter bank to staircases, swirls, tremolos and polyrhythms.

| Control | What it does |
|---|---|
| FILTER 1–8 sliders | Each band's level: 200, 300, 450, 675 Hz, 1, 1.5, 2.2 and 3.4 kHz. |
| PATTERN | 1–12, from the manual's Appendix A. On each step, every filter with a hit in that step opens. |
| BANK | A, or B/LFO (twelve more patterns, with the LFO shifting the filters). |
| RATE | Step speed. |
| ENVELOPE | Each step's shape: 0 choppy, 2 sharp with a smooth decay, 5 tremolo, 6 swirling crossfades, 8 backwards. |
| LFO/SWEEP | On bank B, how far the LFO shifts the filter frequencies. |
| MIX, DRIVE, OUTPUT | Dry/wet, input gain, level. |
| TAP TEMPO | Three taps set the steps to twice the tapped rate; turning RATE gives it back. |
| OUTPUTS (SETUP) | STEREO: filters 1, 3, 5, 7 on the left and 2, 4, 6, 8 on the right. MONO: all on both. |
| SYNC / STEP DIVISION (SETUP) | Steps follow the MPC's tempo. |

**Factory presets (18):** Init, Filter Bank, Upward Staircase, Staircase Rhythm, Swirling Cascades, Growing Tremolo, Crisscross, Tremolo, Brownian Drift, Random-like, Polyrhythm, Rhythmicon, Backwards Steps, Seesaw Panner, Pulsar, Low Formants, Sixteenths Sync, Half Mix Shimmer.

---

## Sync Oscillator FRQ-107

![FRQ-107](docs/screenshots/frq107.png)

Not a filter: a voltage-controlled oscillator played by your input. The input's pitch hard-syncs the VCO, its level shapes the VCO's volume and can sweep its pitch, and the input itself can frequency-modulate it. The result is tearing sync leads, clangs, gongs and synth bass from any monophonic source.

| Control | What it does |
|---|---|
| FREQUENCY | The VCO's pitch, 25 Hz to 1.6 kHz. |
| WAVEFORM | Morphs triangle → saw → square → narrow pulse. |
| SYNC | On: the input's zero crossings (after a 271 Hz low-pass, so on the fundamental) restart the VCO. That locks it to your note, and FREQUENCY sets the timbre. |
| ENV AMOUNT | Your playing's envelope sweeps the VCO up, as far as eight octaves. |
| FM AMOUNT | The input frequency-modulates the VCO: clangs, gongs and sizzle. Louder playing gives more sidebands. |
| MIX | Dry to VCO. |
| DRIVE | Input gain. |
| OUTPUT LEVEL | Final level. |
| MIDI NOTES (SETUP) | A MIDI note sets FREQUENCY (the hardware's 1 V/oct input) until you move the knob. |

The VCO only sounds while you play: an envelope gate closes it when the input goes quiet.

**Factory presets (15):** Init, Basic Sync, Sync+FM, AutoSyncSweep, Drone, Foot Theremin, FM Gongs, FM Sizzler, Electro Drumz, Sync Lead, Square Grind, Thin Pulse, Octave Ghost, Bass Synth, Ring Clang.

---

## Chorus Flanger CFX-108

![CFX-108](docs/screenshots/cfx108.png)

A bucket-brigade chorus and flanger (MN3009 and MN3007 chips) with positive and negative feedback, a seven-wave LFO, tap tempo, and MIDI notes that tune the comb to a pitch.

| Control | What it does |
|---|---|
| TIME | Delay time: 0.6–10 ms on FLANGE, 5–50 ms on CHORUS. The readout shows milliseconds. |
| RANGE | FLANGE or CHORUS. |
| FEEDBACK | Zero at the centre. It sings from four divisions either side; negative feedback sounds an octave down and hollow. |
| LFO WAVE | Sine, triangle, square, saw, ramp, random, smooth random. |
| LFO RATE / AMOUNT | Modulation speed and depth. |
| DRIVE, OUTPUT, MIX | Input gain, level, dry/wet. |
| TAP TEMPO | Three taps set the LFO; turning RATE gives it back. |
| LFO SYNC / DIVISION (SETUP) | The LFO follows the MPC's tempo. |
| R OUT (SETUP) | What the right output carries. WET INVERTED (the factory setting): dry plus inverted wet, wide in stereo, but the wet cancels in mono. DRY INVERTED: the dry side inverted instead. SAME AS L: the same as the left, safe in mono. |
| TIME x (SETUP) | x1, x2, x4, x8: longer delays with less bandwidth, for lo-fi echoes. |
| MIDI NOTES (SETUP) | A note sets the delay to that note's period, so the comb rings at its pitch, until TIME moves. |

**Factory presets (15):** Init, Classic Flanging, Classic Chorus, Vibrato, Random Flange, Pedal Flange, Square Wave Chorus, Ramp Wave Pitch Mod, Jet Plane, Hollow Negative, Ringing Comb, Thick Chorus, Lo-Fi Echo, Drum Flange, Fast Warble.

---

## Distortion GNAW-308

![GNAW-308](pedals/rodent308/docs/skin-preview/1_pedal.png)

The whole 1984 ProCo RAT circuit (LM308 op amp, clipping diodes, FILTER network and JFET output buffer), solved every sample with Lemus's RAT model and optimised to run on the MPC. The screen is drawn after the real pedal.

| Control | What it does |
|---|---|
| DISTORTION | The op amp's gain, from clean boost to full fuzz. |
| FILTER | Turns clockwise to darken the tone. |
| VOLUME | The pedal's output level. |
| INPUT | Gain in front of the pedal, −12 to +24 dB. At 0 dB, full scale is treated as a hot guitar pickup; raise it so line-level drums and synths hit harder. |
| BYPASS | True bypass. |
| OUTPUT | Plugin output level, −24 to +12 dB. |
| QUALITY | Oversampling: x8 BEST is cleanest at high DISTORTION; x4 is the default; x2 LIGHT uses less than half the CPU of x8. Changing it can click. |
| CHANNELS | STEREO: a circuit per side (a mono source costs one). MONO: left and right summed through one circuit. |

**Factory presets (14):** Init, Classic Crunch, Full Gnaw, Clean Boost, Edge Of Breakup, Dark Fuzz, Bright Lead, Bass Grit, Doom Wall, Drum Smash, Synth Bite, Lo-Fi Telephone, Hot Input, Gentle Warmth.

---

## Distortion DST-1

![DST-1](pedals/dst1/docs/skin-preview/1_pedal.png)

The 1978 DS-1 (the made-in-Japan circuit) solved from its schematic: the input buffer, the transistor booster, the op-amp gain stage with the DIST pot, the silicon clipping pair, the dual-path tone network, LEVEL and the output follower, as three exactly coupled parts. Checked against ngspice (output level within 2.5 %). The pedal on the screen is the Blender render of the original, with its own knobs; its CHECK lamp shows BYPASS. Moved here from Analog Spice (model notes: [docs/spice-models/ds1-model.md](docs/spice-models/ds1-model.md)).

| Control | What it does |
|---|---|
| DIST | The op amp's gain. The pedal is never clean: the booster alone clips the diodes at guitar level. |
| TONE | Blends the low-pass and high-pass paths (the mid scoop near the middle). |
| LEVEL | The pedal's output pot. |
| INPUT | Gain in front of the pedal, −12 to +24 dB (0 dB: full scale = a hot guitar pickup). |
| BYPASS | True bypass. |
| OUTPUT, QUALITY, CHANNELS | Output level; oversampling x4 / x2 / x1; STEREO or MONO, as on GNAW-308. |

**Factory presets (14):** Init, Classic Crunch, Full Gain, Mid Scoop, Dark Lead, Bright Edge, Bass Grit, Drum Crush, Synth Fuzz, Low Gain, Hot Input, Lo-Fi Radio, Warm Drive, Wall Of Noise.

---

## Overdrive TS808

![TS808](pedals/ts808/docs/skin-preview/1_pedal.png)

The 1979 TS808 solved from a traced schematic (a hobbyist trace of a unit, not a maker's drawing): the input follower, the JRC4558 stage with the DRIVE pot and the silicon diode pair in its feedback, the 1K / 0.22 µF low-pass, the TONE stage, LEVEL and the output follower. Within 0.1 dB of ngspice. The screen is the Blender render of a 1979-era unit, its lamp showing BYPASS. Moved here from Analog Spice ([docs/spice-models/ts808-model.md](docs/spice-models/ts808-model.md)).

| Control | What it does |
|---|---|
| DRIVE | The 500K audio-taper drive pot. |
| TONE | The 20K tone pot of the second op-amp stage. |
| LEVEL | The 100K output pot. |
| INPUT, BYPASS, OUTPUT, QUALITY, CHANNELS | As on DST-1. |

**Factory presets (14):** Init, Classic Green, Mild Push, Lead Boost, Full Drive, Warm Mids, Bright Crunch, Bass Push, Drum Grit, Synth Warmth, Hot Input, Edge, Dark Blues, Stacked.

---

## Filter VCF-PROFIT

![VCF-PROFIT](pedals/vcfprofit/docs/skin-preview/1_pedal.png)

The Prophet-5's two four-pole lowpass filters, solved per sample from their circuits: **REV 1/2**, four SSM 2040 cells (I = −Iabc tanh(u / 2Vt), unity buffers, 10k / 10k / 200 Ω networks), and **REV 3**, four CEM 3320 current-mode cells with their Q network. Transcribed from the Profit-5 port's netlists and checked against ngspice. Moved here from Analog Spice ([docs/spice-models/ota-filter-model.md](docs/spice-models/ota-filter-model.md)).

| Control | What it does |
|---|---|
| CUTOFF | 20 Hz – 20 kHz: the cells' pole frequency, where the resonance peaks. |
| RESONANCE | The instrument's RES scale, 0–10: both revisions self-oscillate near the top (REV 3 from about 6). |
| ENV AMOUNT | ±4 octaves of cutoff from the input's level (5 = none; 3 ms attack, 120 ms release). |
| RATE, DEPTH (LFO) | A sine on the cutoff, 0.05–20 Hz, up to 4 octaves. |
| MODE | The four stages' pole mixes: LP 24 (the original), LP 12, BP, HP 12, HP 24. Not on the original. |
| REV | REV 1/2 or REV 3 (cross-faded). |
| MIX | Dry / wet, the dry path delayed to match. |
| INPUT | The DRIVE into the cells: the level stays put, only how hard the cells are pushed changes. |
| BYPASS, OUTPUT, QUALITY, CHANNELS | True bypass; output level; x2 BEST (cells at twice the rate) or x1 LIGHT; STEREO or MONO. |

**Factory presets (14):** Init, Warm Low Pass, Resonant Sweep, Auto Wah, Rev 3 Squelch, Dark Pad, Self Oscillate, Band Pass Talk, Thin High Pass, Slow Wobble, Fast Tremble, Drive Push, Duck Down, Half Mix.

---

## Filter VCF-101

![VCF-101](pedals/vcf101/docs/skin-preview/1_pedal.png)

The SH-101's four-pole filter: the IR3109 with its 68k / 68k / 560 Ω networks and 240 pF capacitors, the buffers, and the resonance loop through TR26 / TR27 and the D30 / D31 clamp, solved by Lemus's IR3109 model. A whisper of circuit noise (20 µV) starts the self-oscillation as on the hardware. The panel is the monosynth's own, with its fader caps.

Controls as VCF-PROFIT, without REV: CUTOFF (FREQ), RESONANCE (RES), ENV, the LFO's RATE and depth (MOD), MODE, MIX and INPUT. QUALITY: x4 BEST (the circuit at four times the rate, as the SH-101 model itself runs) or x2 LIGHT.

**Factory presets (14):** Init, Round Low Pass, Acid Squelch, Resonant Sweep, Dark Bass, Self Oscillate, Band Pass Talk, High Pass Air, Slow Wobble, Fast Tremble, Drive Push, Duck Down, Half Mix, Wah Pedal.

---

## Filter VCF-JUNO

![VCF-JUNO](pedals/vcfjuno/docs/skin-preview/1_pedal.png)

The Juno-6 / Juno-106 filter: four OTA integrators of the IR3109 kind with the Juno-style resonance. The Juno's filter chip has no published internals, so the resonance topology is inferred, following the KR-106 emulation's reading of it; **MODEL** picks the resonance law (JUNO-6 or JUNO-106, KR-106's fits to real units), and KR-106's peak-pull fit moves the resonant peak toward the nominal cutoff. **HPF** is the Juno-106's switch ahead of the filter (BOOST, FLAT, 236 Hz, 754 Hz). Those laws come from the GPL-3.0 KR-106 emulation.

Other controls as VCF-PROFIT: CUTOFF (FREQ), RESONANCE (RES), ENV, the LFO's RATE and depth, MODE, MIX, INPUT; QUALITY x2 BEST or x1 LIGHT.

**Factory presets (14):** Init, Warm Strings, Bubbly Sweep, Envelope Pluck, 106 Squelch, Bass Boost, Thin 754, Self Oscillate, Band Pass Vowel, High Pass Air, Slow Swell, Drive Push, Duck Down, Half Mix.

---

## CPU

One instance on an MPC Live III (one A76 core, standalone):

| Pedal | CPU |
|---|---|
| BBD-104 | 2.5 % |
| LPF-101 stereo / mono | 6.1 / 3.6 % |
| PHS-103 6-stage / 12-stage / 12-stage stereo | 3.3 / 5.1 / 9.7 % |
| MRF-105 | 1.6 % |
| FRQ-107 | 1.5 % |
| CFX-108 | 1.5 % |
| GNAW-308 x2 / x4 / x8 | 4.3 / 5.9 / 10.5 % |
| DST-1 x1 / x2 / x4 | 9 / 16–19 / 30 % |
| TS808 x1 / x2 / x4 | 5 / 10 / 20 % |
| VCF-PROFIT x1 / x2 | 10 / 19–26 % |
| VCF-101 x2 / x4 | 16–21 / 21–38 % |
| VCF-JUNO x1 / x2 | 10 / 22–30 % |

The last five are the same circuits as Analog Spice's single plugins, benched there (stereo); not yet benched as Pedal Rack units.

Bypassed pedals sleep and cost almost nothing.

## Install

- **MPC OS 3.10.1 and later:** copy each `sd88me - VST - <Name>` folder into `VST2 Plugins` on the internal drive (or a drive the MPC uses for plugins), then restart the MPC. Each release zip holds one folder. The pedals appear under **sd88me** in the effect list.
- **MPC OS 3.9 (for example a Force):** copy the folder to `/sdcard/Synths/`. Then, with the MPC app stopped, add a plugin-list entry to `MPC.settings` with the pedal's uid and `VST/<slug>-arm32.so`.

User presets live in `MPC Documents/Plugin Presets/Insert Effects/<plugin folder name>/`, outside the plugin folder, so updating a pedal keeps them, as long as its name (and so its folder) stays the same. 1.0.1 renamed every pedal, so move your presets into the new folder name.

**Factory presets after a hand copy.** The MPC loads a preset file only if it names the plugin's library by its exact path, which is not known until the folder is on a drive. Each pedal fills in its own path the first time it loads, so the factory presets show in the PRESET picker from the next load on. The SDK's installers (`mpc_remote.py`, `mpc_local.py`) do it at install.

| Pedal | uid | Library |
|---|---|---|
| BBD-104 | B104 | bbd104 |
| LPF-101 | L101 | lpf101 |
| PHS-103 | P103 | phs103 |
| MRF-105 | M105 | mrf105 |
| FRQ-107 | F107 | frq107 |
| CFX-108 | C108 | cfx108 |
| GNAW-308 | R308 | rodent308 |
| DST-1 | D001 | dst1 |
| TS808 | T808 | ts808 |
| VCF-PROFIT | VP05 | vcfprofit |
| VCF-101 | V101 | vcf101 |
| VCF-JUNO | VJ06 | vcfjuno |

## Building from source

    ./build.sh <slug> test     # offline: circuit checks, the plugin under ASan/UBSan and TSan, the SDK's host simulator
    ./build.sh <slug>          # -> build/folder/sd88me - VST - <Name>/ (arm32 + arm64, skin, validation)
    ./build.sh all

It needs the MPC Plugin SDK (`MPC_SDK` points at its checkout, with `host_sim` built into its `.sdk-tools/`), zig 0.14, g++, Python 3 with Pillow and cairosvg.

- **Repo layout:** each pedal is in `pedals/<slug>/` (circuit `src/engine.h`, front end, parameter table, presets, skin, tests). The shared parts are in `common/`: the Lemus DK solver, the plugin base and the skin library.
- **Skins:** generated with `PEDAL_DIR=pedals/<slug> python3 tools/make_tui.py`. They carry the SD88ME mark and the series' Pedal Rack sigil.
- **Tiles:** the Sounds mode tile and Track Edit icon come from the SDK's `tools/make_tile.py`.
- **Plan:** `docs/PLAN.md` has the series plan and the measurements.

## Licence

AGPL-3.0, because the pedals build on the Lemus solver and RAT model (VCF-JUNO also carries GPL-3.0 constants from the KR-106 emulation, and VCF-PROFIT netlists transcribed from the GPL-3.0 Profit-5 port). See THIRD-PARTY-NOTICES.txt. Moog, Moogerfooger, MF-101 to MF-108M, ProCo, RAT, Boss, DS-1, Ibanez, Tube Screamer, TS808, Sequential, Prophet-5, Roland, SH-101 and Juno are their owners' trademarks. They are used only to say which circuits are modelled; these plugins are not affiliated with any of those companies. The SD88ME mark and sigil are © SD88ME.
