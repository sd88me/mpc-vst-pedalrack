"""MRF-105's tabs for the MPC's 1280x628 plugin area, in the series' look (BBD-104's), after the MF-105 MuRF's panel: the eight
filter sliders with their frequencies, the LEVEL knobs, the ANIMATION controls (PATTERN and BANK, ENVELOPE, RATE) and
LFO / SWEEP, the lamps, TAP and BYPASS footswitches. SETUP: step SYNC and the OUTPUTS. Every control is an existing picture
(CA-72's knobs, rocker caps as fader caps, toggles; via make_skin.py)."""
import make_skin as m
from parts import *  # noqa: F401,F403

ROW = 252
NAME_DY = -88
BANDS = ["200", "300", "450", "675", "1K", "1.5K", "2.2K", "3.4K"]


def nameplate(t):
    t.text(X0 + 30, 46, "sd88me", 34, True, INK, "lm")
    italic(t, X1 - 28, 38, "MRF-105", 26, True)
    italic(t, X1 - 28, 62, "MULTIPLE RESONANCE FILTER ARRAY", 16, True)


def footer(t):
    static_lamp(t, 330, 466, (240, 50, 40), "RATE")
    static_lamp(t, 640, 466, (240, 200, 40), "DRIVE")
    bypass_lamp(t, 950, 466, "BYPASS")
    footswitch(t, "tap", 330, 556, "TAP")
    footswitch(t, "effect", 950, 556, "BYPASS")
    name_plate(t, 640, 556, 250, 56, "RESONANT FILTER ARRAY", "CIRCUIT MODEL")


def filters_tab(params, out):
    keys = ["slider_%d" % (i + 1) for i in range(8)]
    t = Tab("FILTERS", keys + ["drive", "output", "mix", "tap", "effect"])
    nameplate(t)
    f0, f1 = X0, X0 + 760
    plate_box(t, f0, f1, 78, 428, "FILTERS")
    for i, k in enumerate(keys):
        fader(t, k, f0 + 72 + i * 88, 272, 222, BANDS[i] + (" Hz" if i < 4 else "Hz"))
    l0, l1 = f1 + 12, X1
    plate_box(t, l0, l1, 78, 428, "LEVEL")
    lc = (l0 + l1) // 2
    K(t, "drive", lc - 124, ROW, 38, "ends", "DRIVE", ring=56, bw=100, name_dy=NAME_DY)
    K(t, "output", lc, ROW, 38, "ends", "OUTPUT", ring=56, bw=100, name_dy=NAME_DY)
    K(t, "mix", lc + 124, ROW, 38, "drywet", "MIX", ring=56, bw=100, name_dy=NAME_DY)
    footer(t)
    return t


def animation_tab(params, out):
    t = Tab("ANIMATION", ["pattern", "bank", "envelope", "rate", "sweep", "tap", "effect"])
    nameplate(t)
    a0, a1 = X0, X0 + 760
    plate_box(t, a0, a1, 78, 428, "ANIMATION")
    m.add_selector(t, "pattern", a0 + 150, ROW - 4, 40, [str(i) for i in range(1, 13)], "PATTERN", vs=0, name_dy=NAME_DY)
    t.controls.append(dict(kind="readout", key="pattern", cx=a0 + 150, cy=ROW + 92, w=270, h=34, tsize=20))
    chip(t, a0 + 18, 402, "BANK", 14, "solid", pad=11)
    rocker(t, "bank", a0 + 190, 402, "ivory", 92, "A", "B / LFO")
    K(t, "envelope", a0 + 420, ROW, 50, "ten", "ENVELOPE", kind="big", ring=70, bw=140, name_dy=NAME_DY)
    K(t, "rate", a1 - 120, ROW, 50, "ends", "RATE", kind="big", ring=70, bw=160, name_dy=NAME_DY)
    s0, s1 = a1 + 12, X1
    plate_box(t, s0, s1, 78, 428, "LFO / SWEEP")
    K(t, "sweep", (s0 + s1) // 2, ROW, 50, "ten", "BANK A: SHIFT\nBANK B: LFO", kind="big", ring=70, bw=160, name_dy=NAME_DY)
    footer(t)
    return t


def setup_tab(params, out):
    t = Tab("SETUP", ["sync", "div", "outputs"])
    nameplate(t)
    w = (X1 - X0 - 12) // 2
    (a0, a1), (b0, b1) = (X0, X0 + w), (X0 + w + 12, X1)
    plate_box(t, a0, a1, 78, 322, "STEP SYNC")
    toggle(t, "sync", a0 + 140, 232, "ON", "OFF", "SYNC")
    K(t, "div", a1 - 170, 214, 46, "none", "STEP", ring=66, bw=150)
    plate_box(t, b0, b1, 78, 322, "OUTPUTS")
    toggle(t, "outputs", (b0 + b1) // 2, 232, "STEREO", "MONO", "FILTERS")
    plate_box(t, X0, X1, 338, 596, "NOTES")
    lw, nx = 128, X0 + 30
    note_row(t, nx, 392, "PATTERN", "Twelve per bank (the manual's Appendix A): on each step a filter whose row has a hit opens.", lw)
    note_row(t, nx, 432, "ENVELOPE", "0 choppy, 2 sharp with a smooth decay, 5 tremolo, 6 swirling crossfades, 8 backwards.", lw)
    note_row(t, nx, 472, "TAP", "Three taps set the steps to twice the tapped rate. Turning RATE gives it back. SYNC: the MPC's tempo.", lw)
    note_row(t, nx, 512, "STEREO", "Filters 1, 3, 5, 7 on the left, 2, 4, 6, 8 on the right; MONO: all on both.", lw)
    note_row(t, nx, 552, "PRESETS", "Hold the sound: not OUTPUT or BYPASS.", lw)
    return t


ALL = [filters_tab, animation_tab, setup_tab]

QBLOCKS = {
    "FILTERS": [[
        ["slider_1", "slider_2", "slider_3", "slider_4"],
        ["slider_5", "slider_6", "slider_7", "slider_8"],
        ["drive", "output", "mix"],
        ["effect"],
    ]],
    "ANIMATION": [[
        ["pattern", "bank", "envelope", "rate"],
        ["sweep"],
        ["tap"],
        ["effect"],
    ]],
    "SETUP": [[
        ["sync", "div"],
        ["outputs"],
    ]],
}

PRESET_FILE = "mrf105-presets.dat"
PRESET_HOLDS = "The whole sound: not OUTPUT or BYPASS."
TILE_BOX = (52, 30, 592, 250)   # the browser tile: the first sliders
