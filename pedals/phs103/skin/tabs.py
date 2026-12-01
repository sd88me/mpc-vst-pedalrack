"""PHS-103's tabs for the MPC's 1280x628 plugin area, in the series' look (BBD-104's), laid out landscape in the MF-103's
order: LFO (RATE, AMOUNT, LO / HI), PHASER (SWEEP, RESONANCE, 6-STAGE / 12-STAGE), LEVEL (DRIVE, OUTPUT LEVEL); the lamps
and the footswitch below. SETUP: the OUTPUTS (AUDIO, AUX, both, two circuits) and LFO SYNC. Every control is an existing
picture (CA-72's, via make_skin.py)."""
import make_skin as m
from parts import *  # noqa: F401,F403

ROW = 252
NAME_DY = -88


def nameplate(t):
    t.text(X0 + 30, 46, "sd88me", 34, True, INK, "lm")
    italic(t, X1 - 28, 38, "PHS-103", 26, True)
    italic(t, X1 - 28, 62, "TWELVE STAGE PHASER", 16, True)


def phaser_tab(params, out):
    t = Tab("PHASER", ["rate", "amount", "lfo_range", "sweep", "resonance", "stages", "drive", "output", "effect"])
    nameplate(t)
    a0, a1 = X0, X0 + 420
    b0, b1 = a1 + 12, a1 + 12 + 420
    c0, c1 = b1 + 12, X1
    plate_box(t, a0, a1, 78, 428, "LFO")
    K(t, "rate", a0 + 108, ROW, 50, "phs_rate", "RATE", kind="big", ring=70, bw=140, name_dy=NAME_DY)
    K(t, "amount", a1 - 108, ROW, 50, "ten", "AMOUNT", kind="big", ring=70, bw=140, name_dy=NAME_DY)
    chip(t, a0 + 18, 402, "RANGE", 14, "solid", pad=11)
    rocker(t, "lfo_range", a0 + 250, 402, "ivory", 92, "LO", "HI")
    static_lamp(t, a0 + 108 - 56, ROW - 112, (240, 50, 40), "")   # the LFO lamp, bracketed to RATE's name
    t.line(a0 + 52, ROW - 100, a0 + 52, ROW - 88, 2)
    t.line(a0 + 52, ROW - 88, a0 + 74, ROW - 88, 2)
    plate_box(t, b0, b1, 78, 428, "PHASER")
    K(t, "sweep", b0 + 108, ROW, 50, "ten", "SWEEP", kind="big", ring=70, bw=140, name_dy=NAME_DY)
    K(t, "resonance", b1 - 108, ROW, 50, "ten", "RESONANCE", kind="big", ring=70, bw=140, name_dy=NAME_DY)
    chip(t, b0 + 18, 402, "MODE", 14, "solid", pad=11)
    rocker(t, "stages", b0 + 250, 402, "ivory", 92, "6-STAGE", "12-STAGE")
    plate_box(t, c0, c1, 78, 428, "LEVEL")
    lc = (c0 + c1) // 2
    K(t, "drive", lc - 72, ROW, 38, "ends", "DRIVE", ring=56, bw=100, name_dy=NAME_DY)
    K(t, "output", lc + 72, ROW, 38, "ends", "OUTPUT\nLEVEL", ring=56, bw=100, name_dy=NAME_DY)
    static_lamp(t, 250, 466, (240, 200, 40), "LEVEL")
    bypass_lamp(t, 950, 466, "BYPASS")
    footswitch(t, "effect", 950, 556, "BYPASS")
    name_plate(t, 400, 556, 280, 56, "OTA PHASE SHIFTER", "CIRCUIT MODEL")
    return t


def setup_tab(params, out):
    t = Tab("SETUP", ["outputs", "lfo_sync", "lfo_div"])
    nameplate(t)
    w = (X1 - X0 - 12) // 2
    (a0, a1), (b0, b1) = (X0, X0 + w), (X0 + w + 12, X1)
    plate_box(t, a0, a1, 78, 322, "OUTPUTS")
    m.add_selector(t, "outputs", (a0 + a1) // 2, 214, 32, ["AUDIO", "AUX", "BOTH", "STEREO"], None)
    plate_box(t, b0, b1, 78, 322, "LFO SYNC")
    toggle(t, "lfo_sync", b0 + 120, 232, "ON", "OFF", "SYNC")
    K(t, "lfo_div", b1 - 170, 214, 46, "none", "DIVISION", ring=66, bw=150)
    plate_box(t, X0, X1, 338, 596, "NOTES")
    lw, nx = 128, X0 + 30
    note_row(t, nx, 392, "AUDIO", "The phaser's notches.  AUX: the opposite, peaks where AUDIO has notches.", lw)
    note_row(t, nx, 432, "BOTH", "AUDIO left, AUX right: no comb in the sum, the sound swirls (the rotating speaker).", lw)
    note_row(t, nx, 472, "STEREO", "Two circuits, one per side, the same LFO (twice the CPU). The others sum the input.", lw)
    note_row(t, nx, 512, "SYNC", "The LFO follows the MPC's tempo and song position at the chosen division.", lw)
    note_row(t, nx, 552, "PRESETS", "Hold the sound (and OUTPUTS): not OUTPUT LEVEL or BYPASS.", lw)
    return t


ALL = [phaser_tab, setup_tab]

QBLOCKS = {
    "PHASER": [[
        ["rate", "amount", "lfo_range"],                                # LFO
        ["sweep", "resonance", "stages"],                               # PHASER
        ["drive", "output"],                                            # LEVEL
        ["effect"],                                                     # the footswitch
    ]],
    "SETUP": [[
        ["outputs"],
        ["lfo_sync", "lfo_div"],
    ]],
}

PRESET_FILE = "phs103-presets.dat"
PRESET_HOLDS = "The whole sound and OUTPUTS: not OUTPUT LEVEL or BYPASS."
TILE_BOX = (52, 30, 592, 250)   # the browser tile: the LFO section
