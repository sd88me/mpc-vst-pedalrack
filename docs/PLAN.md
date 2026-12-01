# BBD-104 plan and status

## Status log
- 2026-12-01 (offline): circuit model (src/engine.h) from the MF-104 SD/Z schematic (BRD-10-011-360 rev E) and the
  MF-104M manual; front end on the MPC Plugin SDK framework; 20 factory presets, user presets (save via the drawn keyboard,
  delete), skin (DELAY, SYNC, PRESETS tabs). `./build.sh test`: engine 27 checks, host test 125 checks (ASan/UBSan), TSan
  thread pass, SDK host_sim PASS (its silent-input WARN is the delay's own tail). `./build.sh`: arm32 (glibc 2.29) and
  arm64 built, SDK validator 0 errors 0 warnings. x86 desktop CPU: about 1.4 % of a 2.9 ms block (host_sim).
- 2026-12-01 (offline): skin redone after photos of the MF-104M (black face, white legends and title plates, oak cheeks,
  lamp row, chrome footswitches); the case rendered in Blender (tools/blender/panel.py), the controls the existing CA-72
  pictures (the user asked not to model assets that exist). Validator clean, no touch overlaps.
- 2026-12-01 (device: MPC Live III, 3.10.1-era az0x 5.0.18, arm64 beta "BBD-104 Beta"): copied to `/nvme/VST2 Plugins`, MPC app
  restarted; the MPC lists it under External Plugins > sd88me, loads as an insert effect, all three tabs draw as the previews
  (DELAY with Q-Link frames, PRESETS, keyboard). Verified by touch: BYPASS toggles its lamp green/red, RANGE slider flips,
  PRESET menu (double-tap the field, then the data wheel) loads factory presets and the knobs follow, SAVE through the drawn
  keyboard ("Test" -> "U01 Test"), DELETE ("U01 --"); `bbd104-presets.dat` written in the plugin folder. No crash in the log.
  NOT yet checked on a device: audio (no source in the test project), CPU (audio idle during the check), TAP TEMPO from the
  footswitch, SYNC to the MPC tempo, MIDI CCs. The Force (3.9.1, armv7) was unreachable.

- 2026-12-01 (offline): efficiency pass on the engine, about 30 % less CPU while running (x86, best of 7: mono 2.32 -> 1.57 %,
  stereo 2.75 -> 1.87 %) and bypass (no spillover) 2.26 -> 0.04 %: (1) bypassed, faded out, no spillover: the circuit sleeps and the
  input goes straight through (bit-identical), the line starts empty on wake; (2) the spillover tail's two down-samplers only run
  in spillover; (3) the LFO sine and the clock's exp2 at control rate (every 8 circuit samples, sine at the segment middle, the
  other waves every sample); (4) the Sallen-Key filters as biquad cascades of the same netlist response (the Lemus DK solver stays
  for the drive stage). `tests/engine_compare.cpp` holds it to the frozen old engine (`tests/engine_ref.h`, commit 6800985):
  no LFO -100 dB or better, LFO -45..-55 dB (a ~1 us shift in the echo time), spillover tail -145 dB, bypass identical.
  Not done: sleeping when silent, running everything but the drive stage at the host rate, float on armv7 (measure the Force first).

- 2026-12-01 (device: Live III, arm64, the efficiency-pass build, `./build.sh profile`): CPU of the plugin itself, timed inside
  `process()` (log: `/tmp/bbd104-profile.txt` on the device): **2.5 % of one core per instance** at 44.1 kHz / 128-frame blocks
  (avg 73.6 us a call against a 2902 us block; worst block 125-175 us = 4-6 % of the budget; 0 blocks over), the same under
  the Init and Stair Stepper (LONG, feedback 7, ramp LFO) settings; bypassed (circuit asleep) 0.11 % (3.2 us a call). The old
  engine was not run on the device (offline it is ~1.4x the new one's cost, so roughly 3.5 % there). LESSON: sampling the MPC's
  "Audio Processin" thread from outside (earlier in this log) saw nothing of the plugin: the MPC runs plugin tracks on other worker
  threads, and the figure under 1.5 % points above is noise. Use the profile build.

- 2026-12-01 (device: Live III): the reworked skin (LEVEL as its own section, amber value displays on every knob, notes as label
  chips) installed as the plain beta (the profiling build replaced) and checked on all three tabs: every knob's value reads
  (100 MS, 3.0, 5.0, SINE, 0.79 HZ; the SYNC divisions 1/8 and 1/1), the chips and notes panels draw as the previews.

## Open
- Device: the Live III beta is installed (above). Still to do: put audio through it (a sampler or a loop in front) and look at
  the echo, drive and feedback by ear; CPU on the Live III with audio running; TAP counts one tap per press; the value text under
  the knobs (small and dim on the black face: raise its size/colour if hard to read); the Force (armv7, `/sdcard/Synths` +
  MPC.settings, MPC stopped, backup first).
- Listen against recordings of a real MF-104 (compander time constants, the BBD's noise level and saturation point, the
  feedback knob's unity point) and tune; a measured calibration, as Lemus does, needs captures.
- Release: catalog zips through mpc-vst-plugins' `release.py` (portable folder, `--user-data bbd104-presets.dat`),
  `catalog_check.py --catalog`, then a catalog entry.
