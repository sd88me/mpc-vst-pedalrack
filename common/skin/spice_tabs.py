"""The tabs of the units that came from Analog Spice (DST-1, TS808, VCF-101, VCF-JUNO, VCF-PROFIT): each is its own self-contained
hardware across the whole page, in its own style (tools/spice_pages.py: the whole pedal on the pedalboard, or the filter's full-height
rack plate), not the series' Moog face. SETUP, PRESETS and the KEYBOARD are in the same look.

A pedal's skin/tabs.py:
    import spice_tabs as st
    STYLE = st.Style("plate" | "board", ink)
    ALL, QBLOCKS = st.page_tabs("four_pole", style=STYLE, keys={"K1": "cutoff", ..., "BYP": "effect"}, notes=[(label, text), ...],
                                led=(x, y) or None, setup_keys={...})"""
import os
import sys

import make_skin as m
from parts import *  # noqa: F401,F403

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


# ---------------------------------------------------------------------------------------------------------------- whole pages
# Each unit as its own self-contained hardware across the page (tools/spice_pages.py: <store>_page, <store>_setup, <store>_blank): no Moog
# face. style "plate": a filter's rack plate, printed in Liberation Sans in the plate's ink; "board": a pedal on the pedalboard, the notes
# on a card taped to it.
FONTS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "assets", "fonts")


def lib_font(size, bold=True):
    from PIL import ImageFont
    return ImageFont.truetype(os.path.join(FONTS, "LiberationSans-Bold.ttf" if bold else "LiberationSans-Regular.ttf"), int(size * m.SS))


def store_bg(t, store):
    sys.path.insert(0, TOOLS)
    import spice_panel as sp
    bg, _ = sp.panel(store)
    t.hi.alpha_composite(bg.resize((bg.width * m.SS, bg.height * m.SS), Image.LANCZOS), (0, 0))


class Style:
    def __init__(self, kind, ink):
        self.kind, self.ink = kind, ink   # ink: the print's colour (plate) or the card's writing (board)

    def text(self, t, x, y, s, size, bold=True, anchor="mm", fill=None, track=0.0):
        d = t.draw
        f = lib_font(size, bold)
        if not track:
            d.text((x * m.SS, y * m.SS), s, font=f, fill=(fill or self.ink) + (255,), anchor=anchor)
            return
        w = sum(f.getlength(ch) for ch in s) + track * size * m.SS * (len(s) - 1)
        x0 = x * m.SS - (w / 2 if anchor[0] == "m" else w if anchor[0] == "r" else 0)
        for ch in s:
            d.text((x0, y * m.SS), ch, font=f, fill=(fill or self.ink) + (255,), anchor="l" + anchor[1])
            x0 += f.getlength(ch) + track * size * m.SS

    def box(self, t, x0, x1, y0, y1, title):
        """A section: on a plate a printed box with its title in a gap of the top line (Analog Spice's section_box); on the board a card."""
        S = m.SS
        d = t.draw
        if self.kind == "plate":
            gap = len(title) * 14 * 0.62 + 26
            cx = (x0 + x1) / 2
            col = (200, 200, 196, 255)
            for seg in ((x0, y0, cx - gap / 2, y0), (cx + gap / 2, y0, x1, y0), (x1, y0, x1, y1), (x1, y1, x0, y1), (x0, y1, x0, y0)):
                d.line([(seg[0] * S, seg[1] * S), (seg[2] * S, seg[3] * S)], fill=col, width=int(1.6 * S))
            self.text(t, cx, y0, title, 14, True, track=0.22)
        else:
            t.hi.alpha_composite(m.shadow(t.hi.size, (x0 * S, y0 * S, x1 * S, y1 * S), 8, 170, (4, 8), False))
            d.rectangle((x0 * S, y0 * S, x1 * S, y1 * S), fill=(234, 230, 218, 255))
            self.text(t, (x0 + x1) / 2, y0 + 30, title, 20, True)

    def note(self, t, x, y, label, text, label_w=150):
        self.text(t, x, y, label, 15, True, "lm")
        self.text(t, x + label_w, y, text, 15, False, "lm")


TOOLS = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), "tools")


def page_tabs(store, keys, notes, style, page="PEDAL", led=None, setup_keys=None):
    """A unit's PEDAL and SETUP pages from its stored whole pages. keys: the page's parts -> this pedal's keys (BYP -> effect);
    setup_keys likewise for SETUP (OUT, QUAL, CH, IN); led: (x, y) of the effect's lamp, when the unit's own switch has none."""
    setup_keys = setup_keys or {"OUT": "output", "QUAL": "quality", "CH": "channels"}

    def pedal_tab(params, out):
        t = Tab(page, list(dict.fromkeys(["effect"] + list(keys.values()))))
        spice_panel(t, store + "_page", keys, 0)
        if led:
            t.controls.append(dict(kind="picture", key="effect", cx=round(led[0]), cy=round(led[1]), w=44, h=44, n=2,
                                   draw=lambda i: led_dot((70, 235, 90) if i else (240, 50, 40), 44)))
        return t

    def setup_tab(params, out):
        t = Tab("SETUP", list(setup_keys.values()))
        spice_panel(t, store + "_setup", setup_keys, 0)
        if style.kind == "plate":
            for i, (lab, text) in enumerate(notes[:5]):
                style.note(t, 110, 384 + 42 * i, lab, text, 130)
        else:
            for i, (lab, text) in enumerate(notes[:5]):
                style.note(t, 150, 400 + 38 * i, lab, text, 130)
        return t

    sys.path.insert(0, TOOLS)
    import spice_panel as sp

    def blocks(name, kmap):
        _, parts = sp.panel(name)
        ps = sorted([p for p in parts if p["key"] in kmap and kmap[p["key"]] != "effect"], key=lambda p: (p["cy"] > LOW_Y, p["cx"]))
        rows = {}
        for p in ps:
            rows.setdefault(p["cy"] > LOW_Y, []).append(kmap[p["key"]])
        out = []
        for r in sorted(rows):
            ks = rows[r]
            out += [ks[i:i + 4] for i in range(0, len(ks), 4)]
        if "effect" in kmap.values():
            out[-1 if len(out[-1]) < 4 else len(out):] = [out[-1] + ["effect"]] if out and len(out[-1]) < 4 else [["effect"]]
        return out

    qb = {page: [blocks(store + "_page", keys)], "SETUP": [blocks(store + "_setup", setup_keys)]}
    return [pedal_tab, setup_tab], qb


LOW_Y = m.H - 350
