# BBD-104 handoff (2026-12-01)

A circuit-modelled bucket-brigade analog delay for the MPC's plugin host, after the Moog MF-104 (SD/Z board set,
schematic BRD-10-011-360 rev E, with the MF-104M's panel functions). Effect, stereo in/out, VST2 on the MPC Plugin SDK
framework, AGPL-3.0. Repo `~/mpc-vst-pedalrack` (GitHub sd88me/mpc-vst-pedalrack, private). Start with `README.md`, then
`docs/PLAN.md` (the dated status log: read its newest entries first).

## State

Working and checked on a Live III (arm64, MPC OS 3.10.1-era): loads as an insert effect, all three skin tabs draw and
respond, presets save and delete, bypass, RANGE, audio and tempo sync heard and approved by the user, CPU measured. Not
yet run on a Force (armv7, MPC OS 3.9.x) or any other unit. Not released, not in the catalog. The installed beta on the
Live III is the current build ("BBD-104 Beta", uid `B10B`); the release identity is "BBD-104", uid `B104`.

| Thing | Where / value |
|---|---|
| Circuit model | `src/engine.h` (Lemus DK solver in `src/lemus/`, vendored from Lemus' RAT model, AGPL; a `vccs` element and 16-byte vector alignment added) |
| Front end | `src/Bbd104Plugin.cpp` (audio thread owns the circuit; worker does presets/keyboard; MF-104M CC map) |
| Parameters | `vst/params.json` + `tools/local_params.py` -> `src/params.h` (generated); order frozen in `vst/params.lock` (append only); factory presets `vst/presets.json` (20) |
| User presets | 64 slots in `bbd104-presets.dat` in the plugin folder (`src/user_presets.h`), via the drawn keyboard on the PRESETS tab |
| Skin | `skin/tabs.py` (layout), `skin/make_skin.py` (art library, patina), `tools/make_tui.py` (TUI.json), `tools/blender/` (case render), `tools/preview_tui.py` (previews in `docs/skin-preview/`) |
| Tests | `./build.sh test`: `tests/engine_test.cpp` (27), `tests/engine_compare.cpp` (14, new vs frozen old engine `tests/engine_ref.h`), `tests/host_test.cpp` (125, ASan/UBSan + TSan thread pass), SDK `host_sim` |
| Builds | `./build.sh` (release identity), `./build.sh beta`, `./build.sh profile` (beta that logs its own CPU to `/tmp/bbd104-profile.txt` on the device) |

## How it sounds / what it models

Input stage with DRIVE (op amp, Newton per sample), three Sallen-Key anti-alias stages per range, SA572 compander
(2:1 / 1:2), 4096-period clocked bucket ring (the clock sets 40-400 ms SHORT, 80-800 ms LONG; RANGE halves the clock),
reconstruction filters, LM13700-style tanh VCAs, feedback loop reaching unity near 8, self-oscillation above, hiss and
clock drift always on. LFO: sine, triangle, square, saw, ramp, S&H, smooth S&H on the clock. Tap tempo, TIME and LFO SYNC to
the host tempo, SPILLOVER, MIX/SPLIT outputs, MF-104M MIDI CCs (7, 12-16 with LSB +32, 80, 86, 102). Efficiency pass done:
bypassed-with-no-spillover sleeps (bit-identical pass-through), spillover tail filters only in spillover, LFO sine and
clock `exp2` at control rate (every 8 circuit samples), Sallen-Key as biquads (same response). Old-vs-new: no-LFO cases
-100 dB or better, LFO -45..-55 dB (about 1 us of echo timing), spillover tail -145 dB.

CPU on the Live III, measured inside the plugin: 2.5 % of one core per instance (44.1 kHz, 128-sample blocks), 0.11 % bypassed,
worst block 125-175 us of 2,902 us, no overruns. Offline (x86) about 1 % of a core.

## What is NOT done

1. **The Force and other units.** Build is ready (arm32, glibc 2.29 check passes) but never run. Install is the Force route:
   `/sdcard/Synths/<folder>` + a `pluginList-arm` entry in `MPC.settings` (uid `42313034`, file `VST/bbd104-arm32.so`), MPC
   stopped, back up first (see `docs/NOTES.md` and the `mpc-vst-plugin` skill in `mpc-vst-plugins`). Measure CPU there with
   `./build.sh profile`; if it is heavy, the next savings are: run everything but the drive stage at the host rate (about 30-40 %,
   changes the sound slightly: re-listen), float maths on armv7, sleep when silent and idle.
2. **Release.** Needs: a GitHub repo, a version tag, catalog zips per CPU through mpc-vst-plugins' `tools/release.py`
   (`--user-data bbd104-presets.dat`, a `mpc-plugin.json`), `catalog_check.py --catalog`, then the zips attached to a GitHub
   release BEFORE the catalog PR (its build check looks for `*-mpc-armv7.zip`), then `catalog/plugins/bbd104.json`. Recipe and
   pitfalls: `~/mpc-vst-plugins-postlaunch/docs/SDK-PORTING.md` sections 5, 7, 10, 22; model: Acid-303 (`~/mpc-vst-acid303`
   `tools/package_catalog.sh`). Public text must not say "SDK" (rename `build.sh` mentions if needed). Add `tested.json`.
3. **Tuning against the real unit.** The model is built from the schematic and manual, not fitted to recordings. Compander
   time constants (3 ms / 40 ms), bucket noise level, the saturation point, and where feedback reaches unity are estimates.
   A calibration needs captures of an actual MF-104 (the Lemus RAT model's `fit_nam.py` approach).
4. **Factory presets.** The manual's four setups (Stretching Tape, Vibrolay, Stair Stepper, Square Root) were set by eye from the
   manual's drawings. Check them by ear.
5. **Minor skin items.** The TIME and LEVEL lamps are drawn unlit (making them follow the delay time and the level would need
   appended parameters). The LFO Q-Link frame was last seen reaching a few px past the section edge (re-check on the new layout).
   Name: "BBD-104" and the "sd88me" plate are placeholders the user may want to change.

## Decisions and constraints worth keeping

- **No Moog marks or logos** on the skin or in the docs' marketing text; the README names the MF-104 only to say what is modelled,
  with a trademark note. The panel look follows the user's photos of an MF-104M (black face, white plates, oak cheeks).
- **Do not remodel assets that exist.** The case (black powder-coat face, oak cheeks) is rendered in Blender
  (`tools/blender/panel.py`; Docker image `analogspice-blender` from `mpc-vst-acid303/tools/blender/Dockerfile`, `BLENDER_IMAGE`);
  every control is an existing CA-72 picture (GPL-3.0-or-later, notices in `THIRD-PARTY-NOTICES.txt`) drawn via Model-72's library.
- **Skin look:** knob names on one line, a recessed amber value display under every knob, notes as label chips (white plates) never
  loose text, SHORT/LONG a white rocker with the active label bright, patina "slight" (the lighter of the two passes: the user chose it).
- **Param order is frozen** by `vst/params.lock`. New parameters append (TAP, preset buttons and keyboard are after the 17 circuit ones).
- The MPC host nudges parameter 0 (TIME) on every prepare: TIME is harmless to nudge, so no debounce was needed.
- Presets hold the sound, not OUTPUT LEVEL, BYPASS or the OUTPUTS routing.

## Working on the Live III (what cost time)

- Copy the folder to `/nvme/VST2 Plugins/` by staging as a temp dir and renaming over the old one, keeping `bbd104-presets.dat`. The MPC
  caches skins and the loaded `.so`: **every skin or plugin change needs an `acvs` restart** (ask the user; it drops unsaved work).
- The plugin picker: tap External Plugins (expands), data wheel +45..46, tap the manufacturer row (sd88me) to expand it, wheel +2/+3,
  check which row is highlighted (it overshoots to the next plugin easily), then SELECT. Tapping an expanded row collapses it.
  The PRESET field needs a double tap; scrolling a list by touch closes it, use the data wheel.
- **Measure CPU inside the plugin** (`./build.sh profile`). Sampling the MPC's "Audio Processin" thread from outside saw nothing: the
  MPC runs plugin tracks on other worker threads (the first two CPU readings in `docs/PLAN.md` are wrong for this reason, and say so).
- Startup shows two notices about a missing "Plugin Manager G2" plug-in (unrelated, from the project): dismiss them.
- The MPC MCP in a session may point at a different unit than the one you expect: check `device_status` before driving anything.

## Reference files (outside the repo)

`~/mpc-vst-mf104-ref/`: the user's MF-104M manual and the SD/Z schematic as PDFs, rendered pages and extracted text.
`~/src-ext/lemus`: the Lemus checkout the solver came from (commit 31dbe96). Style references: `~/mpc-vst-model72` (skin library),
`~/mpc-vst-acid303` (front end, presets, Blender case, catalog packaging). House method:
`~/mpc-vst-plugins-postlaunch/docs/SDK-PORTING.md`.
