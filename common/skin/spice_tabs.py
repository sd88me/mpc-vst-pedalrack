"""The tabs of the units that came from Analog Spice (DST-1, TS808, VCF-101, VCF-JUNO, VCF-PROFIT): their own panel (spice_panel: the Blender
render or the port-drawn plate, 1280 x 350) along the bottom of the page, as Analog Spice shows it, and the series' face above it with the
logo and name, INPUT, the effect's lamp and the footswitch. SETUP: OUTPUT, QUALITY, CHANNELS and notes, as the rest of the series.

A pedal's skin/tabs.py:
    import spice_tabs as st
    ALL, QBLOCKS = st.tabs(model="DST-1", what="DISTORTION", panel="distortion", keys={"K3": "dist", ...}, pedal_keys=[...],
                           quality=["x4 BEST", "x2", "x1 LIGHT"], notes=[(label, text), ...])"""
import make_skin as m
from parts import *  # noqa: F401,F403

PANEL_Y = m.H - 350
ROW = 172


def led_dot(col, box, d=10):
    """A small lit LED (the unit's own lamp position): a dome and a glow that fades out inside the box."""
    from PIL import ImageFilter
    S = m.SS
    im = Image.new("RGBA", (box * S, box * S), (0, 0, 0, 0))
    g = Image.new("RGBA", im.size, (0, 0, 0, 0))
    c = box * S / 2
    ImageDraw.Draw(g).ellipse((c - 9 * S, c - 9 * S, c + 9 * S, c + 9 * S), fill=col + (150,))
    im.alpha_composite(g.filter(ImageFilter.GaussianBlur(5 * S)))
    r = d * S / 2
    ImageDraw.Draw(im).ellipse((c - r - S, c - r - S, c + r + S, c + r + S), fill=(40, 30, 24, 255))
    ImageDraw.Draw(im).ellipse((c - r, c - r, c + r, c + r), fill=tuple(min(255, v + 40) for v in col) + (255,))
    ImageDraw.Draw(im).ellipse((c - r * 0.45, c - r * 0.6, c, c - r * 0.1), fill=(255, 255, 255, 170))
    return im


def nameplate(t, model, what):
    t.logo(X0 + 30, 46, 44)
    t.text(X1 - 28, 38, model, 26, True, INK, "rm")
    t.text(X1 - 28, 62, what, 16, True, INK, "rm")


def tabs(model, what, panel, keys, pedal_keys, quality, notes, page="PEDAL", extra=None, input_range="in_db", led=None):
    """led: (x, y) of the unit's own lamp in its panel: the effect's lamp goes there, else beside the footswitch."""
    def pedal_tab(params, out):
        t = Tab(page, ["input", "effect"] + pedal_keys)
        nameplate(t, model, what)
        K(t, "input", X0 + 130, ROW, 40, input_range, "INPUT", ring=58, bw=110, name_dy=-74)
        if extra:
            extra(t)
        footswitch(t, "effect", X1 - 110, ROW, "BYPASS", size=104)
        if not led:
            bypass_lamp(t, X1 - 300, ROW - 8, "EFFECT")
        # the panel's top edge: a soft shadow on the face above it
        t.hi.alpha_composite(m.shadow(t.hi.size, (0, PANEL_Y * m.SS, m.W * m.SS, (PANEL_Y + 40) * m.SS), 10, 200, (0, -4), False))
        spice_panel(t, panel, keys, PANEL_Y)
        if led:
            t.controls.append(dict(kind="picture", key="effect", cx=round(led[0]), cy=round(PANEL_Y + led[1]), w=44, h=44, n=2,
                                   draw=lambda i: led_dot((70, 235, 90) if i else (240, 50, 40), 44)))
        return t

    def setup_tab(params, out):
        t = Tab("SETUP", ["output", "quality", "channels"])
        nameplate(t, model, what)
        w = (X1 - X0 - 24) // 3
        (a0, a1), (b0, b1), (c0, c1) = (X0, X0 + w), (X0 + w + 12, X0 + 2 * w + 12), (X0 + 2 * w + 24, X1)
        plate_box(t, a0, a1, 78, 322, "OUTPUT")
        K(t, "output", (a0 + a1) // 2, 216, 46, "trim_db", "LEVEL", ring=66, bw=150)
        plate_box(t, b0, b1, 78, 322, "QUALITY")
        m.add_selector(t, "quality", (b0 + b1) // 2, 214, 32, quality, None)
        plate_box(t, c0, c1, 78, 322, "CHANNELS")
        toggle(t, "channels", (c0 + c1) // 2, 232, "MONO", "STEREO", "CIRCUITS")
        plate_box(t, X0, X1, 338, 596, "NOTES")
        lw, nx = 128, X0 + 30
        for i, (lab, text) in enumerate(notes[:5]):
            note_row(t, nx, 392 + 40 * i, lab, text, lw)
        return t

    # Q-Link groups: the panel's controls left to right in fours (each group stays on the panel), then the face's own (INPUT, MIX, BYPASS)
    import os, sys
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), "tools"))
    import spice_panel as sp
    _, parts = sp.panel(panel)
    xs = {keys[p["key"]]: p["cx"] for p in parts if p["key"] in keys}
    on_panel = sorted([k for k in pedal_keys if k in xs], key=lambda k: xs[k])
    face = ["input"] + [k for k in pedal_keys if k not in xs] + ["effect"]
    blocks = [on_panel[i:i + 4] for i in range(0, len(on_panel), 4)] + [face]
    qb = {page: [blocks], "SETUP": [[["output", "quality", "channels"]]]}
    return [pedal_tab, setup_tab], qb
