# mpc-vst-pedalrack

Circuit-modelled effects pedals for the MPC's built-in plugin host: MPC OS 3.x standalone on the Force, MPC Live, One, X and Key, and the Gen2 units such as the Live III. Each pedal is modelled from its schematic and service manual. The analog stages are netlists solved the way [Lemus](https://github.com/lemus-dev/lemus) solves its machines: trapezoidal discretisation, the nodal DK method, and Newton on the nonlinear parts. Every pedal is built on the MPC Plugin SDK framework and has a native MPC skin.

| Pedal | After | What it is | uid (beta) |
|---|---|---|---|
| [BBD-104](pedals/bbd104/README.md) | MF-104 analog delay | 2 × MN3005 bucket-brigade delay, compander, LFO, tap tempo | B104 (B10B) |
| LPF-101 | MF-101 low-pass filter | 2/4-pole ladder filter, envelope follower | L101 (L10B) |
| PHS-103 | MF-103 12-stage phaser | 6/12-stage OTA phaser, LFO | P103 (P10B) |
| MRF-105 | MF-105 MuRF | 8-band resonant filter bank, animation patterns | M105 (M10B) |
| FRQ-107 | MF-107 FreqBox | VCO with hard sync to the input, envelope and FM | F107 (F10B) |
| CFX-108 | MF-108M cluster flux | MN3009/MN3007 chorus / flanger, 7-wave LFO, tap, MIDI notes | C108 (C10B) |
| RODENT-308 | ProCo RAT | The Lemus RAT circuit, optimised (quality ×2 / ×4 / ×8), with a skin of the real pedal | R308 (R30B) |

![CFX-108](pedals/cfx108/docs/skin-preview/1_flux.png)

## What every pedal has

- Hiss, clock drift and part tolerances are always on. A bypassed signal comes out bit for bit as it went in.
- Factory presets taken from the manual's own setups, plus 64 user presets: + SAVE / − DELETE on the PRESETS tab, named on a drawn keyboard. They are shared by every project and instance, and kept in `<slug>-presets.dat` in the plugin folder.
- Q-Links in panel-shaped groups, readouts in real units (ms, Hz, dB), and MIDI where the hardware has it.
- A beta identity ("<Name> Beta", its own uid) that installs beside the release.

## Cost on the Live III (one instance, standalone)

| Pedal | A76 core |
|---|---|
| BBD-104 | 2.5 % |
| LPF-101 stereo / mono | 6.1 / 3.6 % |
| PHS-103 6 / 12 / 12 stereo | 3.3 / 5.1 / 9.7 % |
| MRF-105 | 1.6 % |
| FRQ-107 | 1.5 % |
| CFX-108 | 1.5 % |
| RODENT-308 ×2 / ×4 / ×8 | 4.3 / 5.9 / 10.5 % |

## Repository

    pedals/<slug>/   one pedal: src/ (circuit engine.h, front end, parameter table), presets, skin/ (tabs.py), skins/ (generated), tests/
    common/          the shared parts: Lemus DK solver and oversampler, the plugin base (user presets, MIDI, readouts), the skin library
    tools/           parameter, skin and preview generators
    docs/PLAN.md     the series plan, status and open estimates

## Build and test

    ./build.sh <slug> test     # offline: circuit checks, front end under ASan/UBSan and TSan, the SDK's host simulator
    ./build.sh <slug>          # -> build/folder/sd88me - VST - <Name>/ (arm32 + arm64, skin, validation)
    ./build.sh <slug> beta     # the same as "<Name> Beta"
    ./build.sh all [beta]

It needs the MPC Plugin SDK with preset files (`MPC_SDK`, default `~/mpc-plugin-builder-sdk-preview`). Build `host_sim` into its `.sdk-tools/` once. It also needs zig 0.14, g++, and Python 3 with Pillow. The skins are generated with `PEDAL_DIR=pedals/<slug> python3 tools/make_tui.py`, and the previews with `tools/preview_tui.py`. The Sounds mode tile and Track Edit icon (`skins/browser_images/`) come from the SDK's `tools/make_tile.py` (`MPC_SDK`, else `~/mpc-plugin-builder-sdk-main`): the first page's tile area behind the name in URW Gothic. Each skin carries the SD88ME mark, a divider and the series' Pedal Rack sigil (ratio 1:6), from the asset pack (`common/skin/assets/brand/`).

## Install

- **MPC OS 3.10.1 and later:** copy `sd88me - VST - <Name>` into `VST2 Plugins` on the internal drive, then restart.
- **MPC OS 3.9 (for example a Force):** copy it to `/sdcard/Synths/`. Then, with the MPC app stopped, add a plugin-list entry (its uid and `VST/<slug>-arm32.so`) to `MPC.settings`.

## Licence

AGPL-3.0, because the pedals build on the Lemus solver and RAT model. See THIRD-PARTY-NOTICES.txt. Moog, Moogerfooger, MF-101 to MF-108M, ProCo and RAT are their owners' trademarks. They are used only to say what is modelled, and these plugins are not affiliated with either company. The SD88ME logo is © SD88ME.
