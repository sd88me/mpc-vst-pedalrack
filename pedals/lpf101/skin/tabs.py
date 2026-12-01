"""LPF-101's tabs for the MPC's 1280x628 plugin area, in the series' look (BBD-104's: a black face between oak cheeks, white
legends, white-outlined sections under white title plates, lamps and the footswitch below), laid out landscape in the
MF-101's order: LEVEL (DRIVE), FILTER (CUTOFF, RESONANCE, 2-POLE / 4-POLE), ENVELOPE (AMOUNT, FAST / SMOOTH), MIX. Every knob
has its value display; notes are label chips. Every control is an existing picture (CA-72's, via make_skin.py)."""
import make_skin as m
from parts import *  # noqa: F401,F403

ROW = 252      # the knobs' row on the FILTER tab
NAME_DY = -88  # every knob's name on one line, 88 px above the row's centre


def nameplate(t):
    t.text(X0 + 30, 46, "sd88me", 34, True, INK, "lm")
    italic(t, X1 - 28, 38, "LPF-101", 26, True)
    italic(t, X1 - 28, 62, "LOWPASS FILTER", 16, True)


def filter_tab(params, out):
    t = Tab("FILTER", ["drive", "cutoff", "resonance", "poles", "amount", "smooth", "mix", "effect"])
    nameplate(t)
    # four sections side by side, 12 apart: LEVEL 200, FILTER 420, ENVELOPE 280, MIX the rest (~240)
    a0, a1 = X0, X0 + 200
    b0, b1 = a1 + 12, a1 + 12 + 420
    c0, c1 = b1 + 12, b1 + 12 + 280
    d0, d1 = c1 + 12, X1
    plate_box(t, a0, a1, 78, 428, "LEVEL")
    K(t, "drive", (a0 + a1) // 2, ROW, 44, "ten", "DRIVE", ring=58, bw=124, name_dy=NAME_DY)
    plate_box(t, b0, b1, 78, 428, "FILTER")
    K(t, "cutoff", b0 + 108, ROW, 50, "mf_cutoff", "CUTOFF", kind="big", ring=70, bw=140, name_dy=NAME_DY)
    K(t, "resonance", b1 - 108, ROW, 50, "ten", "RESONANCE", kind="big", ring=70, bw=140, name_dy=NAME_DY)
    chip(t, b0 + 18, 402, "MODE", 14, "solid", pad=11)
    rocker(t, "poles", b0 + 250, 402, "ivory", 92, "2-POLE", "4-POLE")
    plate_box(t, c0, c1, 78, 428, "ENVELOPE")
    cc = (c0 + c1) // 2
    K(t, "amount", cc, ROW, 44, "ten", "AMOUNT", ring=58, bw=124, name_dy=NAME_DY)
    rocker(t, "smooth", cc, 402, "ivory", 92, "FAST", "SMOOTH")
    plate_box(t, d0, d1, 78, 428, "MIX")
    K(t, "mix", (d0 + d1) // 2, ROW, 44, "drywet", "MIX", ring=58, bw=124, name_dy=NAME_DY)
    # the lamp row, the footswitch, the name plate
    static_lamp(t, 250, 466, (240, 200, 40), "LEVEL")
    static_lamp(t, 450, 466, (240, 50, 40), "ENV")
    bypass_lamp(t, 950, 466, "BYPASS")
    footswitch(t, "effect", 950, 556, "BYPASS")
    name_plate(t, 350, 556, 280, 56, "TRANSISTOR LADDER FILTER", "CIRCUIT MODEL")
    return t


def setup_tab(params, out):
    t = Tab("SETUP", ["output", "channels"])
    nameplate(t)
    w = (X1 - X0 - 12) // 2
    (a0, a1), (b0, b1) = (X0, X0 + w), (X0 + w + 12, X1)
    plate_box(t, a0, a1, 78, 322, "OUTPUT")
    K(t, "output", (a0 + a1) // 2, 216, 46, "trim_db", "LEVEL", ring=66, bw=150)
    plate_box(t, b0, b1, 78, 322, "CHANNELS")
    toggle(t, "channels", (b0 + b1) // 2, 232, "MONO", "STEREO", "CIRCUITS")
    plate_box(t, X0, X1, 338, 596, "NOTES")
    lw, nx = 128, X0 + 30
    note_row(t, nx, 392, "CUTOFF", "15 Hz to 12 kHz, an octave a division. RESONANCE past 8 makes the filter sing at the cutoff.", lw)
    note_row(t, nx, 432, "ENVELOPE", "AMOUNT opens the filter with your playing, up to five octaves. FAST for drums, SMOOTH for chords.", lw)
    note_row(t, nx, 472, "BYPASS", "As the hardware: the dry signal still passes the DRIVE stage. OUTPUT trims both.", lw)
    note_row(t, nx, 512, "CHANNELS", "STEREO: a circuit per side (twice the CPU).  MONO: left + right through one circuit.", lw)
    note_row(t, nx, 552, "PRESETS", "Hold the sound: not the OUTPUT level, BYPASS or CHANNELS.", lw)
    return t


ALL = [filter_tab, setup_tab]

# Q-Link blocks of four (a block = one row of the 16 Q-Links, top row first), per tab, per sub-tab.
QBLOCKS = {
    "FILTER": [[
        ["drive", "cutoff", "resonance", "poles"],                      # LEVEL + FILTER (side by side)
        ["amount", "smooth", "mix"],                                    # ENVELOPE + MIX
        ["effect"],                                                     # the footswitch
    ]],
    "SETUP": [[
        ["output", "channels"],
    ]],
}

PRESET_FILE = "lpf101-presets.dat"
PRESET_HOLDS = "The whole sound: not the OUTPUT level, BYPASS or CHANNELS."
TILE_BOX = (244, 30, 784, 250)   # the browser tile: the FILTER section
