"""CFX-108's tabs for the MPC's 1280x628 plugin area, in the series' look (BBD-104's: a black face between oak cheeks, white
legends, white-outlined sections under white title plates, lamps and footswitches below), laid out landscape in the MF-108M's
order: DELAY (TIME, RANGE, FEEDBACK), LFO (WAVE, RATE, AMOUNT), LEVEL (DRIVE, OUTPUT LEVEL, MIX), LFO TAP TEMPO and BYPASS.
SETUP: LFO SYNC and its division, R OUT, the delay time multiplier, MIDI NOTES. Every control is an existing picture."""
import make_skin as m
from parts import *  # noqa: F401,F403

ROW = 252
NAME_DY = -88


def nameplate(t):
    t.text(X0 + 30, 46, "sd88me", 34, True, INK, "lm")
    italic(t, X1 - 28, 38, "CFX-108", 26, True)
    italic(t, X1 - 28, 62, "CHORUS FLANGER", 16, True)


def flux_tab(params, out):
    t = Tab("FLUX", ["time", "range", "feedback", "wave", "rate", "amount", "drive", "output", "mix", "tap", "effect"])
    nameplate(t)
    a0, a1 = X0, X0 + 400
    b0, b1 = a1 + 12, a1 + 12 + 400
    c0, c1 = b1 + 12, X1
    plate_box(t, a0, a1, 78, 428, "DELAY")
    K(t, "time", a0 + 104, ROW, 50, "ten", "TIME", kind="big", ring=70, bw=140, name_dy=NAME_DY)
    K(t, "feedback", a1 - 104, ROW, 50, "fb_pm", "FEEDBACK", kind="big", ring=70, bw=140, name_dy=NAME_DY)
    chip(t, a0 + 18, 402, "RANGE", 14, "solid", pad=11)
    rocker(t, "range", a0 + 240, 402, "ivory", 92, "FLANGE", "CHORUS")
    plate_box(t, b0, b1, 78, 428, "LFO")
    m.add_selector(t, "wave", b0 + 100, ROW - 10, 30, ["SIN", "TRI", "SQR", "SAW", "RAMP", "RND", "SMTH"], None)
    t.text(b0 + 100, ROW + NAME_DY, "WAVE", 18, True, INK)
    K(t, "rate", b1 - 104, ROW, 50, "mf_rate", "RATE", kind="big", ring=70, bw=140, name_dy=NAME_DY)
    K(t, "amount", b0 + 100, 380, 30, "ten", "", ring=42, bw=100, vs=0)
    t.text(b0 + 160, 380, "AMOUNT", 16, True, INK, "lm")
    plate_box(t, c0, c1, 78, 428, "LEVEL")
    lc = (c0 + c1) // 2
    K(t, "drive", lc - 64, 186, 34, "ends", "DRIVE", ring=48, bw=96, name_dy=-62)
    K(t, "output", lc + 64, 186, 34, "ends", "OUTPUT", ring=48, bw=96, name_dy=-62)
    K(t, "mix", lc, 340, 36, "drywet", "MIX", ring=50, bw=100, name_dy=-64)
    static_lamp(t, 250, 466, (240, 200, 40), "LEVEL")
    static_lamp(t, 450, 466, (240, 50, 40), "LFO")
    footswitch(t, "tap", 450, 556, "LFO TAP TEMPO")
    bypass_lamp(t, 950, 466, "BYPASS")
    footswitch(t, "effect", 950, 556, "BYPASS")
    name_plate(t, 668, 556, 200, 56, "BUCKET BRIGADE", "CIRCUIT MODEL")
    return t


def setup_tab(params, out):
    t = Tab("SETUP", ["sync", "div", "rout", "mult", "notes"])
    nameplate(t)
    w = (X1 - X0 - 36) // 4
    xs = [(X0 + i * (w + 12), X0 + i * (w + 12) + w) for i in range(4)]
    (a0, a1), (b0, b1), (c0, c1), (d0, d1) = xs
    plate_box(t, a0, a1, 78, 322, "LFO SYNC")
    toggle(t, "sync", a0 + 70, 232, "ON", "OFF", "SYNC")
    K(t, "div", a1 - 80, 214, 40, "none", "DIVISION", ring=58, bw=130)
    plate_box(t, b0, b1, 78, 322, "R OUT")
    m.add_selector(t, "rout", (b0 + b1) // 2, 214, 30, ["WET -", "DRY -", "= L"], None)
    plate_box(t, c0, c1, 78, 322, "TIME x")
    m.add_selector(t, "mult", (c0 + c1) // 2, 214, 30, ["x1", "x2", "x4", "x8"], None)
    plate_box(t, d0, d1, 78, 322, "MIDI NOTES")
    toggle(t, "notes", (d0 + d1) // 2, 232, "ON", "OFF", "NOTES")
    plate_box(t, X0, X1, 338, 596, "NOTES")
    lw, nx = 128, X0 + 30
    note_row(t, nx, 392, "FEEDBACK", "Zero at mid-position; it sings from four divisions either side. Negative: an octave down, hollow.", lw)
    note_row(t, nx, 432, "TAP / SYNC", "Three taps set the LFO; turning RATE gives it back. SYNC: the MPC's tempo, at the division.", lw)
    note_row(t, nx, 472, "R OUT", "WET -: dry + inverted wet (the factory setting: wide in stereo, the wet cancels in mono).", lw)
    note_row(t, nx, 512, "TIME x / NOTES", "x2-x8: lo-fi echoes. MIDI notes tune the comb (the note's period) until TIME moves.", lw)
    note_row(t, nx, 552, "PRESETS", "Hold the sound: not OUTPUT, BYPASS, SYNC, R OUT or MIDI NOTES.", lw)
    return t


ALL = [flux_tab, setup_tab]

QBLOCKS = {
    "FLUX": [[
        ["time", "feedback", "range", "mix"],
        ["wave", "rate", "amount", "drive"],
        ["output", "tap", "effect"],
    ]],
    "SETUP": [[
        ["sync", "div", "rout", "mult"],
        ["notes"],
    ]],
}

PRESET_FILE = "cfx108-presets.dat"
PRESET_HOLDS = "The whole sound: not OUTPUT, BYPASS, SYNC, R OUT or MIDI NOTES."
TILE_BOX = (52, 30, 592, 250)   # the browser tile: DELAY and part of LFO
