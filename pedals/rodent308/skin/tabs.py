"""RODENT-308's tabs for the MPC's 1280x628 plugin area. PEDAL is the real pedal (the 1984 White Face's top, drawn at its
measured size from Lemus's measurements: pedal_art.py), unlike the rest of the series; SETUP and PRESETS keep the series' look.
No maker's marks."""
import make_skin as m
from parts import *  # noqa: F401,F403
import pedal_art as art

ROW = 252
NAME_DY = -88


def nameplate(t):
    t.logo(X0 + 30, 46, 44)
    t.text(X1 - 28, 38, "RODENT-308", 26, True, INK, "rm")
    t.text(X1 - 28, 62, "OP-AMP DISTORTION", 16, True, INK, "rm")


def pedal_tab(params, out):
    """The pedal as it is: the 1984 White Face's top at its measured size (pedal_art.py). Beside it, what the pedal does
    not have: INPUT (the plugin's gain in front of it) on the left; the effect's lamp is added to the face."""
    t = Tab("PEDAL", ["input", "distortion", "filter", "volume", "effect"])
    art.draw_page(t)
    for key in ("distortion", "filter", "volume"):
        cx, cy = art.knob_centre(key)
        r = int(art.KN["skirt_d"] / 2 * art.MM) + 6
        K(t, key, round(cx), round(cy), r, None, None, kind=art.knob, vs=0, sweep=150)
    fx, fy = art.footswitch_centre()
    s = art.footswitch_side()
    spr = art.footswitch(s)
    t.controls.append(dict(kind="pair", key="effect", cx=round(fx), cy=round(fy), w=s, h=s, draw=lambda st: spr))
    # the plugin's own: INPUT on the left
    lx = art.PX0 // 2
    t.logo(lx, 60, 48, "mm")
    t.text(lx, 100, "RODENT-308", 16, False, (170, 170, 164))
    t.text(lx, 214, "INPUT", 18, True, INK)
    K(t, "input", lx, 300, 44, "in_db", None, ring=58, bw=124)
    # the effect's lamp on the pedal, right of the footswitch (the hardware has none)
    ex, ey = art.px(70.0, art.FS["y"])
    t.controls.append(dict(kind="picture", key="effect", cx=round(ex), cy=round(ey), w=46, h=46, n=2,
                           draw=lambda i: lamp((70, 235, 90) if i else (240, 50, 40), True)))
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

PRESET_FILE = "rodent308-presets.dat"
PRESET_HOLDS = "The knobs and INPUT: not OUTPUT, BYPASS, QUALITY or CHANNELS."
TILE_BOX = art.TILE_BOX           # the browser tile: the legend box and the three knobs
