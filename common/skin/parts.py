"""The pedal series' shared panel parts, after the MF-104M photos: section plates, label chips, note rows, name plates, sloped
lettering, lamps, footswitches, the BYPASS lamp, rockers and toggles, all from existing pictures (CA-72's, via make_skin.py).
Each pedal's skin/tabs.py lays its tabs out with them: `from parts import *`."""
import os
import sys
from PIL import Image, ImageDraw, ImageFilter, ImageOps

import make_skin as m
from make_skin import INK, SS, Tab, font  # noqa: F401 (re-exported to the tabs)

K = m.add_knob
BLACK = (14, 14, 14)
NOTE = (214, 214, 208)      # a description beside a chip
FACE_X0, FACE_X1 = m.CHEEK, m.W - m.CHEEK


# ---------------------------------------------------------------------------------------------------------------- labels
def plate_box(t, x0, x1, y0, y1, title):
    """A section: a white rounded outline whose top is a white plate with the title in black."""
    d = t.draw
    d.rounded_rectangle((x0 * SS, y0 * SS, x1 * SS, y1 * SS), radius=12 * SS, outline=INK + (255,), width=int(2.2 * SS))
    d.rounded_rectangle((x0 * SS, y0 * SS, x1 * SS, (y0 + 34) * SS), radius=12 * SS, fill=INK + (255,))
    d.rectangle((x0 * SS, (y0 + 16) * SS, x1 * SS, (y0 + 34) * SS), fill=INK + (255,))
    t.text((x0 + x1) / 2, y0 + 18, title, 22, False, BLACK)


def chip_width(s, size=14, pad=11):
    return font(size, True).getlength(s) / SS + 2 * pad


def chip(t, x, y, s, size=14, style="solid", w=None, pad=11):
    """A label chip, left edge at x, centred on y: 'solid' = a white plate with black lettering (the panel's own title
    plates, small); 'outline' = a dark plate with a white edge and white lettering. Returns its right edge."""
    w = w or chip_width(s, size, pad)
    h = size + 15
    box = (x * SS, (y - h / 2) * SS, (x + w) * SS, (y + h / 2) * SS)
    if style == "solid":
        t.draw.rounded_rectangle(box, radius=6 * SS, fill=INK + (255,))
        t.text(x + w / 2, y + 1, s, size, True, BLACK)
    else:
        t.draw.rounded_rectangle(box, radius=6 * SS, fill=(24, 24, 23, 255), outline=(190, 190, 184, 255), width=int(1.6 * SS))
        t.text(x + w / 2, y + 1, s, size, True, INK)
    return x + w


def note_row(t, x, y, label, text, label_w, size=16):
    """A solid chip of fixed width and its description to the right."""
    chip(t, x, y, label, 14, "solid", w=label_w)
    t.text(x + label_w + 18, y + 1, text, size, False, NOTE, "lm")


def name_plate(t, cx, cy, w, h, line1, line2):
    """A small engraved plate: a thin edge, two lines of lettering."""
    t.draw.rounded_rectangle(((cx - w / 2) * SS, (cy - h / 2) * SS, (cx + w / 2) * SS, (cy + h / 2) * SS), radius=8 * SS,
                             fill=(20, 20, 19, 255), outline=(120, 120, 116, 255), width=int(1.6 * SS))
    t.text(cx, cy - 9, line1, 15, True, INK)
    t.text(cx, cy + 12, line2, 12, False, m.DIM)


def italic(t, x, y, s, size, bold=True, fill=INK, anchor="rm"):
    """Sloped lettering (URW Gothic has no italic): the text drawn upright, then sheared."""
    f = font(size, bold)
    w, h = int(f.getlength(s)) + 8 * SS, int(size * SS * 1.6)
    layer = Image.new("RGBA", (w + h, h), (0, 0, 0, 0))
    ImageDraw.Draw(layer).text((h // 2, h // 2), s, font=f, fill=fill + (255,), anchor="lm")
    k = 0.21
    layer = layer.transform(layer.size, Image.AFFINE, (1, k, -k * h / 2, 0, 1, 0), resample=Image.BICUBIC)
    px = x * SS - (layer.width - h // 2 if anchor[0] == "r" else h // 2)
    t.hi.alpha_composite(layer, (int(px), int(y * SS - h / 2)))


# ---------------------------------------------------------------------------------------------------------------- parts
def lamp(colour, lit, d=20):
    """A jewel lamp tinted to a colour: glowing when lit, a dark tinted dome when not."""
    im = m.asset("jewel").resize((d * SS, d * SS), Image.LANCZOS)
    a = im.getchannel("A")
    g = ImageOps.autocontrast(ImageOps.grayscale(im.convert("RGB")))
    if lit:
        c = ImageOps.colorize(g, tuple(int(v * 0.4) for v in colour), tuple(min(255, int(v * 0.6) + 110) for v in colour), mid=colour)
    else:
        c = ImageOps.colorize(g, (12, 12, 12), tuple(int(v * 0.55) for v in colour), mid=tuple(int(v * 0.25) for v in colour))
    c.putalpha(a)
    out = Image.new("RGBA", ((d + 24) * SS, (d + 24) * SS), (0, 0, 0, 0))
    if lit:
        glow = Image.new("RGBA", out.size, (0, 0, 0, 0))
        ImageDraw.Draw(glow).ellipse((5 * SS, 5 * SS, (d + 19) * SS, (d + 19) * SS), fill=colour + (170,))
        out.alpha_composite(glow.filter(ImageFilter.GaussianBlur(6 * SS)))
    ImageDraw.Draw(out).ellipse((11 * SS, 11 * SS, (d + 13) * SS, (d + 13) * SS), outline=(110, 110, 108, 255), width=SS)
    out.alpha_composite(c, (12 * SS, 12 * SS))
    return out


def static_lamp(t, cx, cy, colour, name):
    t.put(lamp(colour, False), cx, cy)
    if name:
        t.text(cx, cy + 24, name, 14, False, INK)


def footswitch_sprite(size=118):
    """A stomp switch from the jack picture (the nut) and the push button picture (the plunger) in chrome."""
    s = size * SS
    im = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    cx = cy = s // 2
    r = int(s * 0.40)
    im.alpha_composite(m.shadow(im.size, (cx - r, cy - r, cx + r, cy + r), 4, 190, (2, 5)))
    nut = m.asset("jack").resize((2 * r, 2 * r), Image.LANCZOS)
    im.alpha_composite(nut, (cx - r, cy - r))
    cap = m.asset("button").resize((int(0.95 * r), int(0.95 * r)), Image.LANCZOS)
    g = ImageOps.autocontrast(ImageOps.grayscale(cap.convert("RGB")))
    chrome = ImageOps.colorize(g, (50, 52, 56), (252, 252, 254), mid=(160, 162, 166))
    mask = Image.new("L", cap.size, 0)   # a round plunger: the square cap cut to a disc
    ImageDraw.Draw(mask).ellipse((int(cap.width * 0.12), int(cap.height * 0.12), int(cap.width * 0.88), int(cap.height * 0.88)), fill=255)
    chrome.putalpha(mask.filter(ImageFilter.GaussianBlur(SS)))
    im.alpha_composite(chrome, (cx - chrome.width // 2, cy - chrome.height // 2))
    return im


def footswitch(t, key, cx, cy, name, size=118):
    """The switch and its name beside it; one picture for both states (its lamp is in the lamp row)."""
    spr = footswitch_sprite(size)
    chip(t, cx - size / 2 - 14 - chip_width(name, 15, 12), cy, name, 15, "solid", pad=12)
    t.controls.append(dict(kind="pair", key=key, cx=cx, cy=cy, w=size, h=size, draw=lambda st: spr))


def bypass_lamp(t, cx, cy, name):
    """The BYPASS lamp follows the effect switch: red when bypassed, green when on."""
    t.text(cx, cy + 24, name, 14, False, INK)
    t.controls.append(dict(kind="picture", key="effect", cx=cx, cy=cy, w=46, h=46, n=2,
                           draw=lambda i: lamp((70, 235, 90) if i else (240, 50, 40), True)))


def slide(t, key, cx, cy, left, right, w=124, h=44):
    """SHORT / LONG: a white slider cap (the ivory rocker picture) in a black slot, at one end or the other."""
    cap = m.rocker_img("ivory", True, int(w * 0.5))
    gp = 9 * SS   # the margin the rocker picture carries round its cap
    cap = cap.crop((gp, gp, cap.width - gp, cap.height - gp))
    cap = cap.resize((int(w * 0.5 * SS), int((h - 8) * SS)), Image.LANCZOS)
    t.text(cx - w / 4, cy - h / 2 - 14, left, 14, False, INK)
    t.text(cx + w / 4, cy - h / 2 - 14, right, 14, False, INK)

    def draw(st):
        im = Image.new("RGBA", ((w + 12) * SS, (h + 12) * SS), (0, 0, 0, 0))
        d = ImageDraw.Draw(im)
        d.rounded_rectangle((6 * SS, 6 * SS, (w + 6) * SS, (h + 6) * SS), radius=3 * SS, fill=(6, 6, 6, 255), outline=(60, 60, 58, 255), width=SS)
        x = (6 + 2) * SS if not st else (6 + w - 2) * SS - cap.width
        im.alpha_composite(m.shadow(im.size, (x, 10 * SS, x + cap.width, 10 * SS + cap.height), 2, 200, (1, 2), False))
        im.alpha_composite(cap, (x, 10 * SS))
        return im

    t.controls.append(dict(kind="pair", key=key, cx=cx, cy=cy, w=w + 12, h=h + 12, draw=draw))


def rocker(t, key, cx, cy, color, w=92, left="", right=""):
    """A rocker switch (CA-72's picture, as Model-72 uses it): lit and pressed on the right = 1, mirrored and dull = 0. Its two
    positions are named in the same picture, the active one bright and the other dim, so the state reads at a glance; the whole
    picture is the tap area."""
    pad, gp = 4, 9
    sp1 = m.rocker_img(color, True, w, False)
    capw, caph = sp1.width / SS - 2 * gp, sp1.height / SS - 2 * gp
    f = font(14, True)
    lw, rw = f.getlength(left) / SS, f.getlength(right) / SS
    cw = m.even(lw + rw + sp1.width / SS + 2 * 12 + 2 * pad)
    ch = m.even(sp1.height / SS) + 2 * pad
    mid = cw / 2 + (lw - rw) / 2      # where the rocker's centre sits, the two names balanced round it
    t.hi.alpha_composite(m.shadow(t.hi.size, ((cx - cw / 2 + mid - capw / 2) * SS, (cy - caph / 2) * SS,
                                              (cx - cw / 2 + mid + capw / 2) * SS, (cy + caph / 2) * SS), 3, 150, (0, 2), False))

    def draw(st):
        im = Image.new("RGBA", (int(cw * SS), int(ch * SS)), (0, 0, 0, 0))
        d = ImageDraw.Draw(im)
        sp = m.rocker_img(color, bool(st), w, False)
        im.alpha_composite(sp, (int(mid * SS - sp.width / 2), int(ch * SS / 2 - sp.height / 2)))
        on, off = INK + (255,), (112, 112, 108, 255)
        d.text(((mid - capw / 2 - 12) * SS, ch * SS / 2), left, font=f, fill=off if st else on, anchor="rm")
        d.text(((mid + capw / 2 + 12) * SS, ch * SS / 2), right, font=f, fill=on if st else off, anchor="lm")
        return im

    t.controls.append(dict(kind="pair", key=key, cx=cx, cy=cy, w=int(cw), h=int(ch), draw=draw))


def toggle(t, key, cx, cy, top, bottom, name):
    """A bat-handle mini toggle (CA-72's), up = 1, its name on a chip above it."""
    so, sn = m.toggle_sprite("down", 40), m.toggle_sprite("up", 40)
    chip(t, cx - chip_width(name, 14, 10) / 2, cy - 82, name, 14, "outline", pad=10)
    t.text(cx, cy - 52, top, 14, True, INK)
    t.text(cx, cy + 52, bottom, 14, True, INK)
    cw, ch = m.even(max(so.width, sn.width) / SS) + 12, m.even(max(so.height, sn.height) / SS) + 12
    t.hi.alpha_composite(m.shadow(t.hi.size, ((cx - 15) * SS, (cy - 15) * SS, (cx + 15) * SS, (cy + 15) * SS), 3, 170))
    t.controls.append(dict(kind="pair", key=key, cx=cx, cy=cy, w=cw, h=ch, draw=lambda st: sn if st else so))


X0, X1 = FACE_X0 + 12, FACE_X1 - 12    # the sections' outer edges


def fader(t, key, cx, cy, h, name, w=40, vs=16):
    """A vertical fader (the MuRF's sliders): the ivory rocker cap (CA-72's picture, as slide() uses it) in a black slot, a
    tick scale beside it, its name on a chip above; its value shows under it."""
    cap = m.rocker_img("ivory", True, int(w * 1.15))
    gp = 9 * SS
    cap = cap.crop((gp, gp, cap.width - gp, cap.height - gp)).resize((int((w - 6) * SS), int(26 * SS)), Image.LANCZOS)
    travel = h - 30
    for i in range(11):   # the scale: 0..10, a long tick every 5
        y = cy + travel / 2 - i * travel / 10
        L = 9 if i % 5 == 0 else 5
        t.line(cx - w / 2 - 6 - L, y, cx - w / 2 - 6, y, 1.6, INK)
    t.text(cx, cy - h / 2 - 16, name, 13, True, INK)
    if vs:   # the recessed display its value sits in (tools/make_tui.py: a 26 px label 2 px under the fader)
        t.draw.rounded_rectangle(((cx - 38) * SS, (cy + h / 2 + 3) * SS, (cx + 38) * SS, (cy + h / 2 + 27) * SS), radius=5 * SS,
                                 fill=(7, 7, 7, 255), outline=(84, 84, 80, 255), width=SS)

    def draw(v):
        im = Image.new("RGBA", (w * SS, h * SS), (0, 0, 0, 0))
        d = ImageDraw.Draw(im)
        d.rounded_rectangle(((w / 2 - 4) * SS, 10 * SS, (w / 2 + 4) * SS, (h - 10) * SS), radius=3 * SS, fill=(4, 4, 4, 255),
                            outline=(70, 70, 66, 255), width=SS)
        y = (h / 2 + travel / 2 - v * travel) * SS
        im.alpha_composite(m.shadow(im.size, (3 * SS, int(y - 11 * SS), (w - 3) * SS, int(y + 15 * SS)), 3, 190, (0, 3), False))
        im.alpha_composite(cap, (3 * SS, int(y - cap.height / 2)))
        d.line((5 * SS, y, (w - 5) * SS, y), fill=(30, 30, 28, 255), width=int(1.6 * SS))   # the cap's index line
        return im

    t.controls.append(dict(kind="strip", key=key, cx=cx, cy=cy, w=w, h=h, frames=48, vs=vs, draw=draw))


def round_off(f):
    """A knob frame's faint square: the picture's alpha is a few percent outside the knob, which on the device tints a square of the page
    (over the label next to the knob). Its alpha is cleared beyond the knob's own circle, with a soft edge."""
    import numpy as np
    a = np.asarray(f.getchannel("A"), dtype=np.float32)
    h, w = a.shape
    yy, xx = np.mgrid[:h, :w]
    r = np.hypot(xx - (w - 1) / 2, yy - (h - 1) / 2) / (min(w, h) / 2)
    k = np.clip((1.0 - r) / 0.12, 0.0, 1.0)   # 1 inside 88 % of the radius, 0 at the edge
    g = f.copy()
    g.putalpha(Image.fromarray((a * k).astype(np.uint8)))
    return g


def spice_panel(t, name, keys, y0, fader_keys=(), alpha=False):
    """A unit's own panel from Analog Spice (tools/spice_panel.py: its Blender-rendered pedal or filter plate and the ports' parts), pasted
    across the page at y0 (1280 x 350), its parts as this pedal's controls: keys maps the chain's part names (K1 ..) to this pedal's keys.
    Rendered knobs are film strips; two-state switches are toggles; faders and slide switches are vertical strips."""
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), "tools"))
    import spice_panel as sp
    bg, parts = sp.panel(name)
    big = bg.resize((bg.width * m.SS, bg.height * m.SS), Image.LANCZOS)
    t.hi.alpha_composite(big, (0, int(y0 * m.SS)))
    for p in parts:
        key = keys.get(p["key"])
        if not key:
            continue
        cx, cy = int(round(p["cx"])), int(round(p["cy"] + y0))
        w, h = m.even(p["w"]), m.even(p["h"])
        fr = p["frames"]
        if p["kind"] == "knob":
            fr = [round_off(f) for f in fr]
        if len(fr) == 2:
            hi = [f.resize((f.width * m.SS, f.height * m.SS), Image.LANCZOS) for f in fr]
            t.controls.append(dict(kind="pair", key=key, cx=cx, cy=cy, w=w, h=h, draw=lambda st, hi=hi: hi[st]))
        else:
            layout = "slider_v" if p["kind"] in ("fader", "state") else "knob"
            t.controls.append(dict(kind="film", key=key, cx=cx, cy=cy, w=w, h=h, frames=fr, layout=layout, alpha=alpha and layout == "knob"))
