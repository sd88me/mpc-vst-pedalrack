"""GNAW-308's tabs for the MPC's 1280x628 plugin area. PEDAL is the real pedal (the 1984 White Face's top, drawn at its
measured size from Lemus's measurements: pedal_art.py) with the plugin's own controls (INPUT, OUTPUT, QUALITY, CHANNELS) and + SAVE / - DELETE
beside it, on the surface it stands on; NOTES and the preset-name keyboard are the same surface. No maker's marks."""
import make_skin as m
from parts import *  # noqa: F401,F403
import pedal_art as art

PRINT = art.PRINT[:3]
DIMINK = (150, 150, 146)
LEFT, RIGHT = art.PX0 // 2, (m.W + art.PX0 + int(art.OW * art.MM)) // 2   # the middle of each side column
X0, X1 = 40, m.W - 40


# the pages other than the pedal (the preset-name keyboard, NOTES) in the pedal's own look: its surface, its print
def page_face(t):
    art.draw_page(t, pedal=False)


def nameplate(t):
    pass   # the name is on the pedal


def plate_box(t, x0, x1, y0, y1, title):
    """A section as the legend box is printed: a thin outline in the print's colour, the title in a gap of the top line."""
    d = t.draw
    S = m.SS
    f = m.font(18, True)
    gap = f.getlength(title) / S + 28
    cx = (x0 + x1) / 2
    for seg in ((x0, y0, cx - gap / 2, y0), (cx + gap / 2, y0, x1, y0), (x1, y0, x1, y1), (x1, y1, x0, y1), (x0, y1, x0, y0)):
        d.line([(seg[0] * S, seg[1] * S), (seg[2] * S, seg[3] * S)], fill=PRINT + (255,), width=int(2 * S))
    t.text(cx, y0, title, 18, True, PRINT)


def note_row(t, x, y, label, text, label_w, size=17):
    t.text(x, y, label, size, True, PRINT, "lm")
    t.text(x + label_w, y, text, size, False, (214, 214, 208), "lm")


KEY = dict(lit=(206, 207, 200), off=(40, 41, 43), edge=(120, 121, 118), ink=(206, 207, 200), ink_lit=(30, 31, 33))
# + SAVE / - DELETE a user preset, on the PEDAL page (tools/make_tui.py: no PRESETS page): key -> (cx, cy, w, h, caption)
PRESET_BUTTONS = {"fav_add": (RIGHT - 85, 540, 160, 56, "+ SAVE"), "fav_del": (RIGHT + 85, 540, 160, 56, "- DELETE")}


def pedal_tab(params, out):
    """The pedal as it is: the 1984 White Face's top at its measured size (pedal_art.py). Beside it, what the pedal does not have: the
    plugin's INPUT and OUTPUT on the left, QUALITY and CHANNELS on the right, and the effect's lamp on the face."""
    t = Tab("PEDAL", ["input", "distortion", "filter", "volume", "effect", "output", "quality", "channels"])
    art.draw_page(t)
    for key in ("distortion", "filter", "volume"):
        cx, cy = art.knob_centre(key)
        r = int(art.KN["skirt_d"] / 2 * art.MM) + 6
        K(t, key, round(cx), round(cy), r, None, None, kind=art.knob, vs=0, sweep=150)
    fx, fy = art.footswitch_centre()
    s = art.footswitch_side()
    spr = art.footswitch(s)
    t.controls.append(dict(kind="pair", key="effect", cx=round(fx), cy=round(fy), w=s, h=s, draw=lambda st: spr))
    # the plugin's own, left: the name, INPUT and OUTPUT
    t.logo(LEFT, 60, 48, "mm")
    t.text(LEFT, 100, "GNAW-308", 16, False, (170, 170, 164))
    for key, cx, name, spec in (("input", LEFT - 82, "INPUT", "in_db"), ("output", LEFT + 82, "OUTPUT", "trim_db")):
        t.text(cx, 214, name, 18, True, INK)
        K(t, key, cx, 300, 44, spec, None, ring=58, bw=124)
    # right: QUALITY and CHANNELS, then the presets
    m.add_selector(t, "quality", RIGHT - 82, 300, 36, ["x8", "x4", "x2"], "QUALITY")
    toggle(t, "channels", RIGHT + 95, 300, "MONO", "STEREO", "CHANNELS")
    t.text(RIGHT, 478, "USER PRESETS", 15, True, DIMINK)
    # the effect's lamp on the pedal, right of the footswitch (the hardware has none)
    ex, ey = art.px(70.0, art.FS["y"])
    t.controls.append(dict(kind="picture", key="effect", cx=round(ex), cy=round(ey), w=46, h=46, n=2,
                           draw=lambda i: lamp((70, 235, 90) if i else (240, 50, 40), True)))
    return t


def notes_tab(params, out):
    t = Tab("NOTES", [])
    page_face(t)
    t.logo(X0 + 40, 60, 48, "mm")
    t.text(X0 + 130, 56, "GNAW-308", 26, True, INK, "lm")
    t.text(X0 + 130, 84, "OP-AMP DISTORTION", 14, True, DIMINK, "lm")
    plate_box(t, X0, X1, 130, 596, "NOTES")
    lw, nx = 150, X0 + 36
    rows = [("CIRCUIT", "The whole pedal solved every sample (Lemus's RAT model): op amp, diodes, FILTER, JFET buffer."),
            ("QUALITY", "Oversampling: x8 (best) is cleanest at high DISTORTION, x2 (light) is a quarter of the CPU. A change can click."),
            ("INPUT", "0 dB: full scale = a hot guitar pickup. Raise it for line-level drums and synths to hit harder."),
            ("CHANNELS", "STEREO: a circuit per side (a mono source costs one).  MONO: left + right through one circuit."),
            ("PRESETS", "Pick one in the PRESET menu at the top of the screen. + SAVE names the sound as it is now (a name that is there"),
            ("", "is overwritten); - DELETE removes the user preset that is picked. Factory presets stay."),
            ("A PRESET HOLDS", "The knobs and INPUT: not OUTPUT, BYPASS, QUALITY or CHANNELS. BYPASS is true bypass.")]
    for i, (lab, text) in enumerate(rows):
        note_row(t, nx, 190 + 58 * i, lab, text, lw)
    return t


ALL = [pedal_tab, notes_tab]

QBLOCKS = {
    "PEDAL": [[
        ["distortion", "filter", "volume", "effect"],
        ["input", "output"],
        ["quality", "channels"],
    ]],
    "NOTES": [[]],
}

PRESET_FILE = "rodent308-presets.dat"
PRESET_HOLDS = "The knobs and INPUT: not OUTPUT, BYPASS, QUALITY or CHANNELS."
TILE_BOX = art.TILE_BOX           # the browser tile: the legend box and the three knobs
