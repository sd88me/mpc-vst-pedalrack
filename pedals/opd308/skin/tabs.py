"""OPD-308's tabs for the MPC's 1280x628 plugin area, in the series' look (BBD-104's: a black face between oak cheeks, white
legends, white-outlined sections under white title plates, the lamp and the footswitch below): INPUT (the plugin's gain in
front of the pedal), then the pedal's own three knobs in its order, DISTORTION, FILTER, VOLUME. SETUP: OUTPUT, QUALITY, CHANNELS.
Every control is an existing picture (CA-72's, via make_skin.py). No maker's marks."""
import make_skin as m
from parts import *  # noqa: F401,F403

ROW = 252
NAME_DY = -88


def nameplate(t):
    t.text(X0 + 30, 46, "sd88me", 34, True, INK, "lm")
    italic(t, X1 - 28, 38, "OPD-308", 26, True)
    italic(t, X1 - 28, 62, "OP-AMP DISTORTION", 16, True)


def pedal_tab(params, out):
    t = Tab("PEDAL", ["input", "distortion", "filter", "volume", "effect"])
    nameplate(t)
    a0, a1 = X0, X0 + 220
    b0, b1 = a1 + 12, X1
    plate_box(t, a0, a1, 78, 428, "INPUT")
    K(t, "input", (a0 + a1) // 2, ROW, 44, "in_db", "GAIN", ring=58, bw=124, name_dy=NAME_DY)
    plate_box(t, b0, b1, 78, 428, "DISTORTION")
    w = (b1 - b0) // 3
    for i, (key, name, dial) in enumerate([("distortion", "DISTORTION", "ten"), ("filter", "FILTER", "ten"), ("volume", "VOLUME", "ten")]):
        K(t, key, b0 + w // 2 + i * w, ROW, 56, dial, name, kind="big", ring=78, bw=150, name_dy=NAME_DY - 8)
    chip(t, b0 + 18, 402, "FILTER", 14, "solid", pad=11)
    t.text(b0 + 110, 402, "clockwise is darker", 16, False, INK, "lm")
    bypass_lamp(t, 950, 466, "BYPASS")
    footswitch(t, "effect", 950, 556, "BYPASS")
    name_plate(t, 400, 556, 280, 56, "OP AMP + DIODE CLIPPER", "CIRCUIT MODEL")
    return t


def setup_tab(params, out):
    t = Tab("SETUP", ["output", "quality", "channels"])
    nameplate(t)
    w = (X1 - X0 - 24) // 3
    (a0, a1), (b0, b1), (c0, c1) = (X0, X0 + w), (X0 + w + 12, X0 + 2 * w + 12), (X0 + 2 * w + 24, X1)
    plate_box(t, a0, a1, 78, 322, "OUTPUT")
    K(t, "output", (a0 + a1) // 2, 216, 46, "trim_db", "LEVEL", ring=66, bw=150)
    plate_box(t, b0, b1, 78, 322, "QUALITY")
    m.add_selector(t, "quality", (b0 + b1) // 2, 214, 32, ["x8 BEST", "x4", "x2 LIGHT"], None)
    plate_box(t, c0, c1, 78, 322, "CHANNELS")
    toggle(t, "channels", (c0 + c1) // 2, 232, "MONO", "STEREO", "CIRCUITS")
    plate_box(t, X0, X1, 338, 596, "NOTES")
    lw, nx = 128, X0 + 30
    note_row(t, nx, 392, "CIRCUIT", "The whole pedal solved every sample (Lemus's RAT model): op amp, diodes, FILTER, JFET buffer.", lw)
    note_row(t, nx, 432, "QUALITY", "Oversampling: x8 is cleanest at high DISTORTION, x2 is a quarter of the CPU. A change can click.", lw)
    note_row(t, nx, 472, "INPUT", "0 dB: full scale = a hot guitar pickup. Raise it for line-level drums and synths to hit harder.", lw)
    note_row(t, nx, 512, "CHANNELS", "STEREO: a circuit per side (a mono source costs one).  MONO: left + right through one circuit.", lw)
    note_row(t, nx, 552, "PRESETS", "Hold the knobs and INPUT: not OUTPUT, BYPASS, QUALITY or CHANNELS. BYPASS is true bypass.", lw)
    return t


ALL = [pedal_tab, setup_tab]

QBLOCKS = {
    "PEDAL": [[
        ["distortion", "filter", "volume", "input"],
        ["effect"],
    ]],
    "SETUP": [[
        ["output", "quality", "channels"],
    ]],
}

PRESET_FILE = "opd308-presets.dat"
PRESET_HOLDS = "The knobs and INPUT: not OUTPUT, BYPASS, QUALITY or CHANNELS."
TILE_BOX = (232, 30, 772, 250)   # the browser tile: DISTORTION and FILTER
