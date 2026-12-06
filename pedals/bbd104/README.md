# BBD-104

A circuit-modelled bucket-brigade analog delay for the MPC's built-in plugin host (MPC OS 3.x standalone: Force, MPC Live /
One / X / Key, and the Gen2 units such as the Live III), after the Moog MF-104 analog delay. Built on the MPC Plugin SDK
framework with a native MPC skin.

![BBD-104 on an MPC Live III](../../docs/screenshots/bbd104.png)

## How it is modelled

The analog stages are the real circuit's parts (MF-104 "SD"/"Z" board set, BRD-10-011-360 rev E), built as netlists and
solved the way [Lemus](https://github.com/lemus-dev/lemus) solves its machines: trapezoidal discretisation, the nodal DK
method, and Newton on the nonlinear parts (the DK solver is Lemus', from its ProCo RAT model, until it is replaced).

| Stage | Parts | Model |
|---|---|---|
| Input buffer + DRIVE | U1-A TL072, C1 47n, R1 10k, R2 1M, C2 220p, P1 50k audio taper, R3 1.5k + C3 22u | netlist, op amp as a transconductance with a saturating output stage, Newton every sample; about 31 dB of drive |
| Anti-alias filter | U11/U12, three unity-gain Sallen-Key stages per range (SHORT: 22k/47k 12n/270p, 4.7n/1n, 15k/47k 3.9n/2.7n; LONG: 27n/560p, 10n/2.2n, 13k/43k 8.2n/5.6n) | linear netlist, compiled to state space; ~3 kHz SHORT, ~1.7 kHz LONG |
| Compander | SA572, 2:1 before the line, 1:2 after it | gain cell + averaging rectifier, attack 3 ms, recovery 40 ms: the breathing and the low noise of the real line |
| Delay line | 2 x MN3005 (8192 buckets), clocked by the LM13700 / LM311 VCO, the two outputs averaged | a clocked bucket chain sampled at the clock's own instants: delay = 4096 / f(clock), 40-400 ms SHORT, 80-800 ms LONG (the range switch halves the clock, so the line's contents drop an octave) |
| Reconstruction filter | U19, two Sallen-Key stages per range | linear netlist |
| VCAs | LM13700 delay, feedback, direct-mix and delay-mix VCAs behind 10k / 150 R input dividers | tanh of the attenuated input (the warmth of the mix and of a saturating feedback loop) |
| Op amps on the 15 V supply | rails about 6 V either side of the bias | soft limits |

Hiss and clock drift are always on (Lemus' rule), the bucket noise inside the compander. The circuit runs at twice the
host rate up to 48 kHz; the bypass is mixed in at the host rate, so a bypassed signal comes out exactly as it went in.

## Controls

DELAY tab: TIME, RANGE (SHORT / LONG), FEEDBACK (unity near 8, self-oscillation above), DRIVE, OUTPUT LEVEL, MIX, the
LFO's WAVE (sine, triangle, square, saw, ramp, sample & hold, smooth S&H), RATE (0.05-50 Hz) and AMOUNT (the TIME range
narrows as AMOUNT grows, as on the hardware), and the TAP TEMPO and BYPASS footswitches with the SPILLOVER toggle (bypass
lets the line ring out).

SYNC tab: TIME SYNC and LFO SYNC to the MPC's tempo with a division each, what TAP TEMPO sets (TIME or LFO), and OUTPUTS:
MIX (the mix on both sides) or SPLIT (the mix out on the left, the delay out alone on the right, like the hardware's two
output jacks).

MIDI: the MF-104M's panel controller numbers: 7/39 OUTPUT, 12/44 TIME, 13/45 FEEDBACK, 14/46 MIX, 15/47 RATE,
16/48 AMOUNT (14-bit pairs), 102 WAVE, 86 RANGE, 80 BYPASS.

## Presets

The PRESET menu lists 20 factory presets (among them the manual's four setups: Stretching Tape, Vibrolay, Stair Stepper,
Square Root) and 64 user slots. They are MPC preset files (`.xpl`): the factory ones in the plugin folder's `Presets/`, the
user ones in the MPC's `Plugin Presets/Insert Effects/` folder, so updating the plugin keeps them. On the PRESETS tab,
+ SAVE PRESET names the sound on the drawn keyboard and stores it; - DELETE PRESET removes the user preset that is picked.
A preset picked from the PRESET menu holds the sound: not OUTPUT LEVEL, BYPASS or the OUTPUTS routing. The series README has
the details.

## Build and test

    ./build.sh bbd104 test     # offline: the circuit's checks, the front end under ASan/UBSan and TSan, the SDK's host simulator
    ./build.sh bbd104         # -> build/folder/sd88me - VST - BBD-104/ (arm32 + arm64, skin, validation)
    ./build.sh bbd104 beta     # the same as "BBD-104 Beta" (uid B10B), to install beside a release

Needs the MPC Plugin SDK (`MPC_SDK` points at its checkout), zig 0.14, g++, Python 3 with Pillow.
The skin is generated: `python3 tools/make_tui.py` (art: `skin/make_skin.py` + `skin/tabs.py`), previews with
`python3 tools/preview_tui.py [kb=1]` into `docs/skin-preview/` (offline previews with the touch areas outlined; the screenshots in the README are device captures). The look follows photos of the MF-104M: the case (black
powder-coated face, oiled oak cheeks) is rendered in Blender (`tools/blender/panel.py`, Cycles, in Docker: the image from
mpc-vst-acid303's `tools/blender/Dockerfile`, named by `BLENDER_IMAGE`, default `analogspice-blender`), re-rendered only when
the Blender scripts change. The controls are not modelled again: they are the existing CA-72 pictures (knobs, pointer knob,
toggles, ivory rocker as the SHORT / LONG slider, jewel lamps, jack and push button as the footswitches, screws), laid on the
render with their shadows. The silkscreen is drawn in URW Gothic; no maker's logos are reproduced. Layout: the hardware's LEVEL column is a section of its own (DRIVE, OUTPUT LEVEL, MIX in a row, each named above its knob), every knob has a recessed amber value display, and notes are label chips with their description beside them.

## Install

- MPC OS 3.10.1 and later: copy the folder `sd88me - VST - Analog Delay BBD-104` (from the release zip) into `VST2 Plugins` on the internal drive, restart.
- MPC OS 3.9 (e.g. a Force): copy it to `/sdcard/Synths/` and add a plugin-list entry (uid `B104`, file
  `VST/bbd104-arm32.so`) in `MPC.settings` with the MPC app stopped.

## Licence

AGPL-3.0 (the Lemus solver it builds on). See THIRD-PARTY-NOTICES.txt for the parts from Lemus, CA-72, URW, the MPC
Plugin SDK and sd88me's other ports. Moog, Moogerfooger and MF-104 are Moog Music's trademarks, used only to say what is
modelled; BBD-104 is not affiliated with Moog Music.
