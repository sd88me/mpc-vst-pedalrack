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
- Not yet on a device.

## Open
- Device: install the beta (`./build.sh beta`) on the Force (3.9.1, /sdcard/Synths + MPC.settings) and the Live III
  (`/nvme/VST2 Plugins`), check the skin (toggles' direction, value text size and colour on the aluminium, the footswitch
  lamps), CPU on both, and that TAP from the footswitch counts one tap per press.
- Listen against recordings of a real MF-104 (compander time constants, the BBD's noise level and saturation point, the
  feedback knob's unity point) and tune; a measured calibration, as Lemus does, needs captures.
- Release: catalog zips through mpc-vst-plugins' `release.py` (portable folder, `--user-data bbd104-presets.dat`),
  `catalog_check.py --catalog`, then a catalog entry.
