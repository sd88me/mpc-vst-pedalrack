#!/usr/bin/env python3
"""Draws a pedal's MPC skin (first BBD-104's) for the MPC's 1280x628 plugin area: the art library is Model-72's (github.com/sd88me/mpc-vst-model72,
skin/make_skin.py), restyled as a Moogerfooger-style unit: a brushed aluminium face with black legends between walnut cheeks,
with CA-72's pictures (skin/assets/: knobs, toggles, jacks, jewels, walnut, screws) and its typeface (URW Gothic).

    python3 skin/make_skin.py vst/          # -> vst/art/*.png, vst/layout.conf, vst/preview/*.png

Each tab is drawn once at 2x (the silkscreen: titles, scales, numerals, rules) and each control is then a filmstrip or an
on/off pair cut from that tab with the control in each position, so a frame sits exactly over its place in the background.
Needs Pillow."""
import copy
import json
import math
import os
import random
import sys

from PIL import Image, ImageChops, ImageDraw, ImageEnhance, ImageFilter, ImageFont, ImageOps

HERE = os.path.dirname(os.path.abspath(__file__))
A = os.path.join(HERE, "assets")
SS = 2
W, H = 1280, 628
WOOD = 28
Y_OFF = 86          # layout y = plugin y + 86 (Force Shadow's)
INK = (236, 236, 230)     # white silkscreen on the black face
DIM = (150, 150, 146)
TITLE = (236, 236, 230)
CHEEK = 40                # the oak cheeks' width
REPO = os.path.dirname(os.path.dirname(HERE))
PEDAL = os.path.basename(os.path.abspath(os.environ.get("PEDAL_DIR", "bbd104")))
PANEL = os.path.join(REPO, "build", PEDAL, "skin", "panel.png")
BLENDER_IMAGE = os.environ.get("BLENDER_IMAGE", "analogspice-blender")


def render_panel(samples=96):
    """The case (black powder-coated face, oak cheeks) rendered by tools/blender/panel.py in Docker, at SS; again only when
    the Blender scripts are newer than the last render."""
    root = REPO
    scripts = [os.path.join(root, "tools", "blender", f) for f in ("panel.py", "common.py")]
    os.makedirs(os.path.dirname(PANEL), exist_ok=True)
    spec = os.path.join(os.path.dirname(PANEL), "panel.json")
    want = json.dumps({"size": [W, H], "cheek": CHEEK})
    same = os.path.exists(spec) and open(spec).read() == want
    if same and os.path.exists(PANEL) and all(os.path.getmtime(PANEL) > os.path.getmtime(f) for f in scripts):
        return
    with open(spec, "w") as f:
        f.write(want)
    import subprocess
    cmd = ["docker", "run", "--rm", "-u", "%d:%d" % (os.getuid(), os.getgid()), "-e", "HOME=/tmp", "-v", root + ":/w", BLENDER_IMAGE,
           "blender", "-b", "--factory-startup", "--python-exit-code", "1", "-P", "/w/tools/blender/panel.py", "--",
           "/w/build/%s/skin/panel.json" % PEDAL, "/w/build/%s/skin/panel.png" % PEDAL, str(samples), str(SS)]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode:
        sys.exit("Blender failed:\n" + r.stdout[-4000:] + r.stderr[-2000:])
FRAMES = 64


def asset(n, mode="RGBA"):
    return Image.open(os.path.join(A, n + ".png")).convert(mode)


FONTS = {}


def font(size, bold=False):
    k = (size, bold)
    if k not in FONTS:
        FONTS[k] = ImageFont.truetype(os.path.join(A, "URWGothic-%s.otf" % ("Demi" if bold else "Book")), int(round(size * SS)))
    return FONTS[k]


def even(x):
    n = int(math.ceil(x))
    return n + (n & 1)


def polar(cx, cy, r, deg):
    a = math.radians(deg)
    return cx + r * math.sin(a), cy - r * math.cos(a)


# ---------------------------------------------------------------- materials

_cache = {}


def face_panel(w, h):
    """The panel's black textured face: the picture's lighting is flattened out (it has none worth keeping and its
    gradients showed as seams), darkened, made to tile without a join, and laid in plain (unmirrored) tiles."""
    if "face" not in _cache:
        ts = 512
        f = asset("face", "L").resize((ts, ts), Image.LANCZOS)
        low = f.filter(ImageFilter.GaussianBlur(40))
        d = ImageChops.subtract(ImageChops.add(f, Image.new("L", f.size, 128)), low)       # grain around mid grey
        d = d.point(lambda v: max(0, min(255, int(22 + (v - 128) * 0.95))))
        # tileable: cross-fade the picture with itself shifted by half a tile, weighted by distance from the middle
        sh = ImageChops.offset(d, ts // 2, ts // 2)
        wx = Image.new("L", (ts, ts))
        for x in range(ts):
            u = x / ts
            v = int(255 * (0.5 - 0.5 * math.cos(2 * math.pi * u)))
            wx.paste(v, (x, 0, x + 1, ts))
        wy = wx.rotate(90)
        mask = ImageChops.multiply(wx, wy)
        # (the centre keeps the shifted copy's seam-free middle, the edges the original: both are continuous across a tile edge)
        t = Image.composite(d, sh, mask)
        r, g, bb = [t.point(lambda v, m=m: min(255, int(v * m))) for m in (1.04, 1.0, 0.94)]
        _cache["face"] = Image.merge("RGB", (r, g, bb))
    f = _cache["face"]
    ts = f.width
    out = Image.new("RGB", (w, h))
    for iy in range(0, h // ts + 1):
        for ix in range(0, w // ts + 1):
            out.paste(f, (ix * ts, iy * ts))
    return out


def alu_face(w, h):
    """The aluminium face: light brushed metal, the grain running across, a soft fall-off of the light toward the bottom."""
    if ("alu", w, h) not in _cache:
        noise = Image.effect_noise((6, h), 22).resize((w, h), Image.BILINEAR)
        img = ImageChops.add(Image.new("L", (w, h), 196), noise, 1.0, -128)
        fine = Image.effect_noise((w // 4, h), 10).resize((w, h), Image.BILINEAR)
        img = ImageChops.add(img, fine, 1.0, -128)
        shade = Image.linear_gradient("L").resize((w, h)).point(lambda v: 14 - v * 22 // 255)
        img = ImageChops.add(img, shade, 1.0, 0)
        _cache[("alu", w, h)] = ImageOps.colorize(img, (70, 72, 76), (246, 247, 249)).convert("RGB")
    return _cache[("alu", w, h)].copy()


def walnut_strip(w, h, y0):
    if "walnut" not in _cache:
        wn = asset("walnut", "RGB")
        _cache["walnut"] = wn.resize((W * SS, int(wn.height * W * SS / wn.width)), Image.LANCZOS)
    wn = _cache["walnut"]
    return wn.crop((0, y0, w, y0 + h))


def brushed(w, h):
    """Brushed aluminium, the grain running up and down."""
    noise = Image.effect_noise((w, 6), 36).resize((w, h), Image.BILINEAR)
    img = ImageChops.add(Image.new("L", (w, h), 176), noise, 1.0, -128)
    shade = Image.linear_gradient("L").rotate(90).resize((w, h))      # a little lighter at the left
    img = ImageChops.add(img, shade.point(lambda v: 22 - v // 6), 1.0, 0)
    return ImageOps.colorize(img, (40, 42, 44), (236, 237, 239)).convert("RGB")


# ---------------------------------------------------------------- sprites

def sprite(name, w):
    im = asset(name)
    return im.resize((w, max(1, round(im.height * w / im.width))), Image.LANCZOS)


def shadow(layer_size, box, blur=4, alpha=150, off=(0, 3), ellipse=True):
    sh = Image.new("RGBA", layer_size, (0, 0, 0, 0))
    d = ImageDraw.Draw(sh)
    x0, y0, x1, y1 = box
    (d.ellipse if ellipse else d.rounded_rectangle)((x0 + off[0] * SS, y0 + off[1] * SS, x1 + off[0] * SS, y1 + off[1] * SS), fill=(0, 0, 0, alpha))
    return sh.filter(ImageFilter.GaussianBlur(blur * SS))


def tint_ivory(im):
    a = im.getchannel("A")
    g = ImageOps.grayscale(im.convert("RGB"))
    g = ImageOps.autocontrast(g, cutoff=2)
    c = ImageOps.colorize(g, (70, 64, 52), (250, 244, 226), mid=(206, 198, 178))
    c.putalpha(a)
    return c


def jewel(lit):
    im = asset("jewel")
    if lit:
        return im
    a = im.getchannel("A")
    rgb = im.convert("RGB").point(lambda v: int(v * 0.42))
    rgb = Image.merge("RGB", (rgb.getchannel(0).point(lambda v: int(v * 0.8)), rgb.getchannel(1), rgb.getchannel(2)))
    rgb.putalpha(a)
    return rgb


# ---------------------------------------------------------------- the tab canvas

class Tab:
    def __init__(self, name, qlinks, silver=()):
        self.name = name
        self.qlinks = qlinks
        self.silver = silver            # "l", "r"
        render_panel()
        self.hi = Image.open(PANEL).convert("RGBA")
        self.controls = []              # things that need frames
        self.lines = []                 # layout lines (no frames)
        self.extra_layers = []
        self._screws()

    # -- frame
    def _screws(self):
        """Black pan-head screws down the face beside each cheek, as the hardware's."""
        scr = asset("screw").resize((14 * SS, 14 * SS), Image.LANCZOS)
        g = ImageOps.grayscale(scr.convert("RGB")).point(lambda v: int(v * 0.42))
        dark = Image.merge("RGBA", (g, g, g, scr.getchannel("A")))
        for x in (CHEEK + 16, W - CHEEK - 16):
            for y in (24, H // 2, H - 24):
                self.hi.alpha_composite(shadow(self.hi.size, ((x - 7) * SS, (y - 7) * SS, (x + 7) * SS, (y + 7) * SS), 2, 160, (1, 2)))
                self.hi.alpha_composite(dark, ((x - 7) * SS, (y - 7) * SS))

    def _wood_and_ends(self):
        w, h = W * SS, H * SS
        top = walnut_strip(w, WOOD * SS, 250)
        bot = walnut_strip(w, WOOD * SS, 700)
        # the panel's shadow under the wood
        for y in range(6 * SS):
            a = int(120 * (1 - y / (6.0 * SS)) ** 2)
            for (yy, flip) in ((WOOD * SS + y, 0), (h - WOOD * SS - 1 - y, 1)):
                self.hi.alpha_composite(Image.new("RGBA", (w, 1), (0, 0, 0, a)), (0, yy))
        self.hi.paste(top, (0, 0))
        self.hi.paste(bot, (0, h - WOOD * SS))
        d = ImageDraw.Draw(self.hi)
        d.line([(0, WOOD * SS), (w, WOOD * SS)], fill=(14, 10, 8, 255), width=2 * SS)
        d.line([(0, h - WOOD * SS), (w, h - WOOD * SS)], fill=(14, 10, 8, 255), width=2 * SS)
        d.line([(0, WOOD * SS - SS), (w, WOOD * SS - SS)], fill=(96, 70, 52, 255), width=SS)
        # screws in the top wood
        scr = asset("screw").resize((9 * SS, 9 * SS), Image.LANCZOS)
        for x in (60, 640, 1220):
            self.hi.alpha_composite(scr, (x * SS, (WOOD // 2 - 4) * SS))
        # aluminium ends
        ew = 14 * SS
        for side in self.silver:
            strip = brushed(ew, h - 2 * WOOD * SS)
            x = 0 if side == "l" else w - ew
            self.hi.paste(strip, (x, WOOD * SS))
            d = ImageDraw.Draw(self.hi)
            ex = x + ew - 1 if side == "l" else x
            d.line([(ex, WOOD * SS), (ex, h - WOOD * SS)], fill=(20, 20, 20, 255), width=SS)

    @property
    def draw(self):
        return ImageDraw.Draw(self.hi)

    # -- silkscreen
    def text(self, x, y, s, size=14, bold=True, fill=INK, anchor="mm"):
        self.draw.text((x * SS, y * SS), s, font=font(size, bold), fill=fill, anchor=anchor)

    def brand(self, svg, cx, cy, h, alpha=0.8):
        """An SD88ME brand piece (assets/brand/*.svg, cream), h final px tall at its own aspect, centred on (cx, cy)."""
        import cairosvg, io
        png = cairosvg.svg2png(url=os.path.join(A, "brand", svg), output_height=int(h * SS * 2))
        im = Image.open(io.BytesIO(png)).convert("RGBA")
        im = im.resize((max(1, im.width // 2), int(h * SS)), Image.LANCZOS)
        im.putalpha(im.getchannel("A").point(lambda v: int(v * alpha)))
        self.hi.alpha_composite(im, (int(cx * SS - im.width / 2), int(cy * SS - im.height / 2)))

    def logo(self, x, y, h=44, anchor="lm"):
        """The SD88ME mark, a divider and the series' Pedal Rack sigil (asset pack, ratio 1:6) (as Jupe-6's header), h px tall; x is the left end, or the
        middle with anchor "mm"."""
        w = 2 * h + 20
        x0 = x - w / 2 if anchor[0] == "m" else x
        self.brand("mark-large-cream.svg", x0 + h / 2, y, h)
        self.line(x0 + h + 10, y - h * 0.4, x0 + h + 10, y + h * 0.4, 1.2, (170, 170, 166))
        self.brand("pedal-rack-cream.svg", x0 + h * 1.5 + 20, y, h * 0.96)

    def line(self, x0, y0, x1, y1, w=2, fill=INK):
        self.draw.line([(x0 * SS, y0 * SS), (x1 * SS, y1 * SS)], fill=fill, width=max(1, int(w * SS)))

    def title(self, x, s):
        self.text(x, H - WOOD - 28, s, 33, True, TITLE)

    def rule(self, x):
        self.line(x, WOOD + 10, x, H - WOOD - 8, 2, (200, 196, 184, 210))

    def hrule(self, x0, x1, y):
        self.line(x0, y, x1, y, 2, (200, 196, 184, 210))

    def put(self, im, cx, cy):
        """Paste an RGBA sprite (hi-res) centred at (cx, cy) final pixels."""
        self.hi.alpha_composite(im, (int(round(cx * SS - im.width / 2)), int(round(cy * SS - im.height / 2))))

    def dial(self, cx, cy, r, spec, name=None, name_dy=-1, ring=None):
        """A knob's silkscreen: shadow, the scale's ticks and numerals round it, its name above."""
        ring = ring or r + 20
        self.hi.alpha_composite(shadow(self.hi.size, ((cx - r) * SS, (cy - r) * SS, (cx + r) * SS, (cy + r) * SS)))
        scale(self, cx, cy, r, ring, spec)
        if name:
            y = cy - ring - 12 if name_dy == -1 else cy + name_dy
            for i, ln in enumerate(name.split("\n")):
                self.text(cx, y - (len(name.split("\n")) - 1 - i) * 15, ln, 14, True, INK)

    def glass(self, cx, cy, w, h):
        g = asset("display-glass", "RGB").resize((w * SS, h * SS), Image.LANCZOS)
        g = g.point(lambda v: int(v * 0.75))
        m = Image.new("L", g.size, 0)
        ImageDraw.Draw(m).rounded_rectangle((0, 0, g.width - 1, g.height - 1), radius=6 * SS, fill=255)
        x, y = int(cx * SS - g.width / 2), int(cy * SS - g.height / 2)
        d = self.draw
        d.rounded_rectangle((x - 3 * SS, y - 3 * SS, x + g.width + 3 * SS, y + g.height + 3 * SS), radius=8 * SS, fill=(8, 8, 8), outline=(70, 66, 60), width=SS)
        self.hi.paste(g, (x, y), m)

    def button_row(self, cx, cy, labels, w=112, h=44, gap=8, lit=None):
        """A bank of amber push tabs (MODE's); `lit` the one lit."""
        n = len(labels)
        x0 = cx - (n * w + (n - 1) * gap) / 2
        for i, s in enumerate(labels):
            bx = x0 + i * (w + gap)
            tab_button(self, bx + w / 2, cy, w, h, s, i == lit)


def tab_button(t, cx, cy, w, h, label, lit):
    box = (int((cx - w / 2) * SS), int((cy - h / 2) * SS), int((cx + w / 2) * SS), int((cy + h / 2) * SS))
    if lit:
        glow = Image.new("RGBA", t.hi.size, (0, 0, 0, 0))
        ImageDraw.Draw(glow).rounded_rectangle((box[0] - 4 * SS, box[1] - 4 * SS, box[2] + 4 * SS, box[3] + 4 * SS), radius=9 * SS, fill=(255, 150, 40, 170))
        t.hi.alpha_composite(glow.filter(ImageFilter.GaussianBlur(7 * SS)))
    base = asset("button").resize((box[2] - box[0], box[3] - box[1]), Image.LANCZOS)
    amber = (255, 168, 62) if lit else (150, 78, 18)
    a = base.getchannel("A")
    g = ImageOps.grayscale(base.convert("RGB"))
    g = ImageOps.autocontrast(g)
    c = ImageOps.colorize(g, tuple(int(v * 0.55) for v in amber), tuple(min(255, int(v * 1.12)) for v in amber))
    c.putalpha(a)
    t.hi.alpha_composite(c, (box[0], box[1]))
    t.text(cx, cy, label, 14, True, (60, 28, 4) if lit else (84, 40, 8))


# ---------------------------------------------------------------- scales

def lin(n):
    return [i / (n - 1) for i in range(n)]


def _tlog(v):   # TIME's printed seconds (the LONG range, 80-800 ms) at their places on the exponential law
    return math.log10(v / 0.08)


def _rlog(v):   # LFO RATE's printed Hz (0.05-50 Hz, exponential)
    return math.log10(v / 0.05) / 3


DIALS = {
    "mf_time": ([(_tlog(v), s) for v, s in ((0.1, ".1"), (0.2, ".2"), (0.3, ".3"), (0.6, ".6"))], [0.0, 1.0] + [_tlog(v) for v in (0.1, 0.2, 0.3, 0.6)]),
    "mf_rate": ([(0, ".05"), (_rlog(0.8), ".8"), (_rlog(3), "3"), (_rlog(12), "12"), (1, "50")], lin(11)),
    "mf_cutoff": ([(0, "15"), (0.2, "60"), (0.4, "250"), (0.6, "1k"), (0.8, "4k"), (1, "12k")], lin(11)),   # LPF-101: an octave a division
    "phs_rate": ([(math.log(v) / math.log(250), str(v)) for v in (1, 4, 16, 64, 250)], [math.log(v) / math.log(250) for v in (1, 2, 4, 8, 16, 32, 64, 125, 250)]),  # PHS-103: RATE's legend
    "trim_db": ([((v + 24) / 36, ("+" if v > 0 else "") + str(v)) for v in (-24, -12, 0, 12)], [(v + 24) / 36 for v in range(-24, 13, 6)]),
    "in_db": ([((v + 12) / 36, ("+" if v > 0 else "") + str(v)) for v in (-12, 0, 12, 24)], [(v + 12) / 36 for v in range(-12, 25, 6)]),  # OPD-308: INPUT
    "fb_pm": ([(0, "-"), (0.5, "0"), (1, "+")], lin(11)),  # CFX-108: FEEDBACK, zero at mid-position
    "frq_hz": ([(0, "25"), (1 / 3, "100"), (2 / 3, "400"), (1, "1.6k")], lin(13)),  # FRQ-107: FREQ, an octave every two minor ticks
    "frq_wave": ([(0, "TRI"), (1 / 3, "SAW"), (2 / 3, "SQR"), (1, "PULSE")], lin(10)),  # FRQ-107: WAVEFORM
    "plain": ([], lin(11)),
    "drywet": ([(0, "DRY"), (1, "WET")], lin(11)),
    "ends": ([(0, "0"), (1, "10")], lin(11)),
    "none": ([], []),
    # each: (labels [(fraction, text)], minor fractions)
    "ten": ([(i / 10, str(i)) for i in range(0, 11, 2)], lin(11)),
    "tune": ([(i / 4, str(i - 2)) for i in range(5)], lin(5)),
    "cutoff": ([(i / 4, str(2 * i - 4)) for i in range(5)], lin(9)),
    "freq": ([(i / 14, str(i - 7)) for i in (0, 2, 4, 6, 7, 8, 10, 12, 14)], lin(15)),
    "time": ([(0, "10"), (0.2, "200"), (0.4, "600"), (0.6, "1"), (0.8, "5"), (1, "10")], lin(11)),
    "mix": ([(0, "OSC 3"), (0.25, "2"), (0.5, "5"), (0.75, "8"), (1, "NOISE")], lin(11)),
    "voices": ([(i / 8, str(i + 2)) for i in range(9)], lin(9)),
    "drive": ([(i / 4, str(6 * i)) for i in range(5)], lin(9)),
    "level": ([((v + 30) / 42, ("+" if v > 0 else "") + str(v)) for v in (-30, -20, -10, 0, 10)], [(v + 30) / 42 for v in range(-30, 13, 5)]),
    "detune": ([(i / 4, str(25 * i)) for i in range(5)], lin(9)),
    "bend": ([(v / 8.07, str(v)) for v in (0, 2, 4, 6, 8)], [v / 8.07 for v in range(0, 9)]),
}


def scale(t, cx, cy, r, ring, spec):
    labels, minors = DIALS[spec]
    for f in minors:
        a = -135 + 270 * f
        x0, y0 = polar(cx, cy, r + 5, a)
        x1, y1 = polar(cx, cy, r + 10, a)
        t.line(x0, y0, x1, y1, 1.6, INK)
    for f, s in labels:
        a = -135 + 270 * f
        x0, y0 = polar(cx, cy, r + 4, a)
        x1, y1 = polar(cx, cy, r + 12, a)
        t.line(x0, y0, x1, y1, 2.2, INK)
        x, y = polar(cx, cy, ring + (4 if len(s) > 2 else 0), a)
        t.text(x, y, s, 12 if len(s) < 4 else 10, True, INK)


WAVES = {
    "sine": [(-7 + 14 * i / 16, -5 * math.sin(2 * math.pi * i / 16)) for i in range(17)],
    "sh": [(-7, 2), (-3, 2), (-3, -5), (1, -5), (1, 4), (4, 4), (4, -2), (7, -2)],
    "smooth": [(-7, 2), (-4, 1.5), (-2.5, -3), (-1, -5), (1, -4), (2.5, 3), (4, 4), (5.5, -1), (7, -2)],
    "tri": [(-7, 5), (0, -5), (7, 5)],
    "shark": [(-7, 5), (-3, -5), (1, 3), (7, -5)],
    "saw": [(-7, 5), (7, -5), (7, 5)],
    "rev": [(-7, -5), (7, 5), (7, -5)],
    "sq": [(-7, 5), (-7, -5), (0, -5), (0, 5), (7, 5)],
    "wide": [(-7, 5), (-7, -5), (3, -5), (3, 5), (7, 5)],
    "narrow": [(-7, 5), (-4, 5), (-4, -5), (0, -5), (0, 5), (7, 5)],
}


def sel_angle(i, n):
    return -120 + 240 * i / (n - 1)


def selector(t, cx, cy, r, labels, name=None, name_dy=None):
    """A six-way pointer knob's silkscreen: its positions' ticks and legends (text or a waveform's drawing)."""
    ring = r + 22
    t.hi.alpha_composite(shadow(t.hi.size, ((cx - r) * SS, (cy - r) * SS, (cx + r) * SS, (cy + r) * SS)))
    for i, lab in enumerate(labels):
        a = sel_angle(i, len(labels))
        x0, y0 = polar(cx, cy, r + 4, a)
        x1, y1 = polar(cx, cy, r + 11, a)
        t.line(x0, y0, x1, y1, 2.2, INK)
        x, y = polar(cx, cy, ring, a)
        if lab in WAVES:
            pts = [(x + px * 0.95, y + py * 0.95) for px, py in WAVES[lab]]
            t.draw.line([(px * SS, py * SS) for px, py in pts], fill=INK, width=int(1.8 * SS), joint="curve")
        else:
            t.text(x, y, lab, 12, True, INK)
    if name:
        t.text(cx, cy - ring - 14 if name_dy is None else cy + name_dy, name, 14, True, INK)


# ---------------------------------------------------------------- control frames

def knob_sprite(kind, d):
    name = {"knob": "knob", "big": "knob-big", "pointer": "pointer"}[kind]
    im = asset(name)
    cap = {"knob": 0.578, "big": 0.653, "pointer": 0.43}[kind]
    body = {"knob": 0.978, "big": 0.989, "pointer": 0.81}[kind]
    size = d / body                      # the picture's width so that the body's diameter is d
    s = int(round(size * SS * 1.0))
    return im.resize((s, s), Image.LANCZOS), cap


def turned(spr, cap, deg):
    s = spr.width
    rot = spr.rotate(-deg, resample=Image.BICUBIC)
    # the spun cap keeps its sheen whichever way the knob turns
    m = Image.new("L", (s, s), 0)
    r = int(cap * s / 2)
    ImageDraw.Draw(m).ellipse((s / 2 - r, s / 2 - r, s / 2 + r, s / 2 + r), fill=255)
    rot.paste(spr, (0, 0), m)
    return rot


def crop_hi(tab, cx, cy, w, h):
    x0, y0 = int(round((cx - w / 2) * SS)), int(round((cy - h / 2) * SS))
    return tab.hi.crop((x0, y0, x0 + w * SS, y0 + h * SS))


def to_rgb_final(im, w, h):
    return im.convert("RGB").resize((w, h), Image.LANCZOS)


def strip_from(frames, w, h, alpha=False):
    out = Image.new("RGBA" if alpha else "RGB", (w, h * len(frames)), (0, 0, 0, 0))
    for i, f in enumerate(frames):
        out.paste(f, (0, i * h))
    return out


class Out:
    def __init__(self, root):
        self.root = root
        self.art = os.path.join(root, "art")
        import shutil
        shutil.rmtree(self.art, ignore_errors=True)       # (the art is all generated: no stale pictures)
        os.makedirs(self.art, exist_ok=True)
        self.layout = []

    def save(self, im, name):
        im.save(os.path.join(self.art, name), optimize=True)

    def add(self, line):
        self.layout.append(line)


def default_norm(params, key):
    p = params.get(key)
    if p is None:            # the front end's own (TAP): off
        return 0.0
    if "options" in p:
        return p["options"].index(p["default"]) / max(1, len(p["options"]) - 1)
    return (p["default"] - p["min"]) / (p["max"] - p["min"])


def readout_box(t, cx, cy, rr, w=92):
    """The recessed display the knob's value text sits in: where tools/make_tui.py puts the value label (its box is 30 px
    high, 13 px under the knob widget; widget = 2 rr + 10)."""
    y0, y1 = cy + rr + 15, cy + rr + 41
    t.draw.rounded_rectangle(((cx - w // 2) * SS, y0 * SS, (cx + w // 2) * SS, y1 * SS), radius=5 * SS, fill=(7, 7, 7, 255),
                             outline=(84, 84, 80, 255), width=SS)


def add_knob(t, key, cx, cy, r, spec, name, kind="knob", vs=22, bw=104, ring=None, name_dy=-1, sweep=135):
    """A knob: scale and name into the background, its value display, a 64-frame filmstrip, the layout line. name_dy: the
    name's baseline relative to the knob's centre (the same on every knob of a row puts the names on one line). spec None:
    no scale or name (the tab drew them). kind: a picture name, or a function (hi-res side, degrees) -> RGBA. sweep: the
    travel either side of 12 o'clock."""
    side = 2 * r + 10
    if spec is not None:
        t.dial(cx, cy, r, spec, name, name_dy=name_dy, ring=ring)
    if vs:
        readout_box(t, cx, cy, r)
    t.controls.append(dict(kind="knob", key=key, cx=cx, cy=cy, r=r, side=side, sprite=kind, vs=vs, bw=bw, sweep=sweep))


def add_selector(t, key, cx, cy, r, labels, name, vs=22, name_dy=None):
    side = even((2 * r - 4) / 0.81) + 6
    selector(t, cx, cy, r, labels, name, name_dy)
    if vs:
        readout_box(t, cx, cy, (side - 10) // 2)
    t.controls.append(dict(kind="selector", key=key, cx=cx, cy=cy, r=r, side=side, vs=vs, bw=2 * r + 40, n=len(labels)))


def age(t, seed=11):
    """A slight patina on the finished face (everything drawn so far, before the controls): a fine scatter of scratches, a few
    dropouts in the white lettering with a faint unevenness in it, and soft smudges where a hand rests. The same marks on
    every tab (one physical face); the controls laid on afterwards are clean."""
    import numpy as np
    arr = np.asarray(t.hi.convert("RGB"), dtype=np.float32)
    h, w, _ = arr.shape
    rng = np.random.default_rng(seed)
    x0, x1 = (CHEEK + 2) * SS, (W - CHEEK - 2) * SS

    def soft(sigma, scale=1.0):
        n = Image.fromarray((rng.random((h // 4, w // 4)) * 255).astype(np.uint8)).resize((w, h), Image.BICUBIC)
        n = np.asarray(n.filter(ImageFilter.GaussianBlur(sigma)), dtype=np.float32) / 255.0
        return (n - n.mean()) / (n.std() + 1e-6) * scale

    face = np.zeros((h, w), bool)
    face[:, x0:x1] = True
    lum = arr.mean(axis=2)
    ink = face & (lum > 150)
    # the lettering: faintly uneven; thin print (letters, rules, plate edges, not the solid plates) with a few tiny dropouts
    uneven = 1.0 + 0.035 * soft(SS * 12)
    arr[ink] *= uneven[ink][:, None]
    solid = np.asarray(Image.fromarray((ink * 255).astype(np.uint8)).filter(ImageFilter.MinFilter(4 * SS + 1)), dtype=np.uint8) > 0
    thin = ink & ~solid
    fine = Image.fromarray((rng.random((h, w)) * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(0.6 * SS))
    fine = np.asarray(fine, dtype=np.float32)
    drop = thin & (fine > np.percentile(fine[thin], 98.4))
    arr[drop] = arr[drop] * 0.6 + 30.0 * 0.4
    # scratches: short pale lines, mostly along the face's axes, a few longer
    sc = Image.new("L", (w, h), 0)
    d = ImageDraw.Draw(sc)
    for i in range(100):
        long = i % 14 == 0
        n = rng.integers(14, 70) * SS * (2 if long else 1)
        a = rng.choice([0.0, 90.0, 180.0]) + rng.normal(0, 14)
        x, y = rng.integers(x0, x1), rng.integers(30 * SS, (H - 30) * SS)
        ex, ey = x + n * math.cos(math.radians(a)) / 1.0, y + n * math.sin(math.radians(a))
        d.line([(x, y), (ex, ey)], fill=int(rng.integers(40, 110)), width=max(1, SS // 2))
    sc = np.asarray(sc.filter(ImageFilter.GaussianBlur(0.45 * SS)), dtype=np.float32) / 255.0
    sc *= face
    arr += (232.0 - arr) * (sc * 0.21)[..., None] * (1.0 - ink[..., None] * 0.8)
    # smudges: a hand's soft, slightly lighter, slightly less glossy patches
    sm = np.clip(soft(SS * 60), 0, None)
    sm = sm / (sm.max() + 1e-6)
    arr += (arr.mean(axis=2, keepdims=True) * 0 + 70.0 - arr * 0.0) * (sm * 0.10 * face)[..., None] * (1.0 - ink[..., None])
    t.hi = Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8)).convert("RGBA")


def render_controls(t, out, params, preview):
    if not getattr(t, "no_age", False):      # a tab that draws its own face (OPD-308's pedal) keeps it as drawn
        age(t)
    final_bg = t.hi.convert("RGB").resize((W, H), Image.LANCZOS)
    prev = final_bg.convert("RGBA")
    for c in t.controls:
        k = c["kind"]
        key = c.get("key")
        if k in ("knob", "selector"):
            side, r = c["side"], c["r"]
            kind = c.get("sprite", "pointer" if k == "selector" else "knob")
            sweep = c.get("sweep", 135)   # degrees either side of 12 o'clock
            if callable(kind):            # a knob drawn per angle by its tab: kind(hi-res side, degrees) -> RGBA
                spr = cap = None
            else:
                d = 2 * r - (0 if kind != "pointer" else 4)
                spr, cap = knob_sprite(kind, d if kind != "big" else d)
            n = c.get("n", 6) if k == "selector" else FRAMES
            frames = []
            for i in range(n):
                v = i / (n - 1)
                deg = sel_angle(i, n) if k == "selector" else -sweep + 2 * sweep * v
                bgc = crop_hi(t, c["cx"], c["cy"], side, side)
                kn = kind(bgc.width, deg) if callable(kind) else turned(spr, cap, deg)
                bgc.alpha_composite(kn, ((bgc.width - kn.width) // 2, (bgc.height - kn.height) // 2))
                frames.append(to_rgb_final(bgc, side, side))
            out.save(strip_from(frames, side, side), key + ".png")
            dn = default_norm(params, key)
            prev.alpha_composite(frames[int(round(dn * (n - 1)))].convert("RGBA"), (int(c["cx"] - side / 2), int(c["cy"] - side / 2)))
            rr = (side - 10) // 2
            out.add('knob cx=%d cy=%d r=%d label="" key=%s strip=art/%s.png frames=%d ns=0 vs=%d bw=%d' %
                    (c["cx"], c["cy"] + Y_OFF, rr, key, key, n, c["vs"], c["bw"]))
        elif k == "pair":
            w, h = c["w"], c["h"]
            imgs = []
            for st in (0, 1):
                bgc = crop_hi(t, c["cx"], c["cy"], w, h)
                spr = c["draw"](st)
                bgc.alpha_composite(spr, ((bgc.width - spr.width) // 2, (bgc.height - spr.height) // 2))
                imgs.append(to_rgb_final(bgc, w, h))
            out.save(imgs[0], key + "_off.png")
            out.save(imgs[1], key + "_on.png")
            dn = default_norm(params, key)
            prev.alpha_composite(imgs[int(dn >= 0.5)].convert("RGBA"), (int(c["cx"] - w / 2), int(c["cy"] - h / 2)))
            out.add('toggle cx=%d cy=%d label="" key=%s img=art/%s_off.png img_on=art/%s_on.png w=%d h=%d ns=0' %
                    (c["cx"], c["cy"] + Y_OFF, key, key, key, w, h))
        elif k == "wheel":
            w, h, n = c["w"], c["h"], 48
            frames = []
            for i in range(n):
                bgc = crop_hi(t, c["cx"], c["cy"], w, h)
                spr = wheel_sprite(w, h, i / (n - 1))
                bgc.alpha_composite(spr, (0, 0))
                frames.append(to_rgb_final(bgc, w, h))
            out.save(strip_from(frames, w, h), key + ".png")
            prev.alpha_composite(frames[0].convert("RGBA"), (int(c["cx"] - w / 2), int(c["cy"] - h / 2)))
            out.add('slider_v cx=%d cy=%d w=%d h=%d label="" key=%s strip=art/%s.png frames=%d ns=0 vs=0' % (c["cx"], c["cy"] + Y_OFF, w, h, key, key, n))
        elif k == "strip":
            # a vertical control drawn per position by its own function (a fader): a film strip, laid out as slider_v
            w, h, n = c["w"], c["h"], c.get("frames", 48)
            frames = []
            for i in range(n):
                bgc = crop_hi(t, c["cx"], c["cy"], w, h)
                spr = c["draw"](i / (n - 1))
                bgc.alpha_composite(spr, ((bgc.width - spr.width) // 2, (bgc.height - spr.height) // 2))
                frames.append(to_rgb_final(bgc, w, h))
            out.save(strip_from(frames, w, h), key + ".png")
            dn = default_norm(params, key)
            prev.alpha_composite(frames[int(round(dn * (n - 1)))].convert("RGBA"), (int(c["cx"] - w / 2), int(c["cy"] - h / 2)))
            out.add('slider_v cx=%d cy=%d w=%d h=%d label="" key=%s strip=art/%s.png frames=%d ns=0 vs=%d' %
                    (c["cx"], c["cy"] + Y_OFF, w, h, key, key, n, c.get("vs", 0)))
        elif k == "film":
            # ready-made frames (final size, RGBA) laid over the face: a rendered knob (layout "knob") or a fader / slide switch ("slider_v")
            w, h, fr = c["w"], c["h"], c["frames"]
            frames = []
            for f in fr:
                if c.get("alpha"):   # transparent frames: the knob alone over the page, so no square of baked page can show beside it
                    g = Image.new("RGBA", (w, h), (0, 0, 0, 0))
                    g.alpha_composite(f, ((w - f.width) // 2, (h - f.height) // 2))
                    frames.append(g)
                    continue
                bgc = to_rgb_final(crop_hi(t, c["cx"], c["cy"], w, h), w, h).convert("RGBA")
                bgc.alpha_composite(f, ((w - f.width) // 2, (h - f.height) // 2))
                frames.append(bgc.convert("RGB"))
            n = len(frames)
            out.save(strip_from(frames, w, h, bool(c.get("alpha"))), key + ".png")
            dn = default_norm(params, key)
            prev.alpha_composite(frames[int(round(dn * (n - 1)))].convert("RGBA"), (int(c["cx"] - w / 2), int(c["cy"] - h / 2)))
            if c.get("layout", "knob") == "knob":
                out.add('knob cx=%d cy=%d r=%d label="" key=%s strip=art/%s.png frames=%d ns=0 vs=0 bw=%d' %
                        (c["cx"], c["cy"] + Y_OFF, (max(w, h) - 10) // 2, key, key, n, max(w, 60)))   # the widget is 2r + 10: the strip's own size
            else:
                out.add('slider_v cx=%d cy=%d w=%d h=%d label="" key=%s strip=art/%s.png frames=%d ns=0 vs=0' % (c["cx"], c["cy"] + Y_OFF, w, h, key, key, n))
        elif k == "picture":
            # display only: one picture per value of its parameter (a lamp that follows a switch), no touch area
            files = []
            for i in range(c["n"]):
                bgc = crop_hi(t, c["cx"], c["cy"], c["w"], c["h"])
                spr = c["draw"](i)
                bgc.alpha_composite(spr, ((bgc.width - spr.width) // 2, (bgc.height - spr.height) // 2))
                f = to_rgb_final(bgc, c["w"], c["h"])
                name = "%s_lamp_%d.png" % (key, i)
                out.save(f, name)
                files.append("art/" + name)
                if i == int(round(default_norm(params, key) * (c["n"] - 1))):
                    prev.alpha_composite(f.convert("RGBA"), (int(c["cx"] - c["w"] / 2), int(c["cy"] - c["h"] / 2)))
            out.add('picture x=%d y=%d w=%d h=%d key=%s files="%s"' % (c["cx"] - c["w"] // 2, c["cy"] - c["h"] // 2 + Y_OFF, c["w"], c["h"], key, ",".join(files)))
        elif k == "options":
            # a bank of tabs: one picture an option (that option lit), under clear segments that pick it
            files = []
            for i in range(c["n"]):
                tmp = copy.copy(t)
                tmp.hi = t.hi.copy()
                c["lit"](tmp, i)
                f = to_rgb_final(crop_hi(tmp, c["cx"], c["cy"], c["w"], c["h"]), c["w"], c["h"])
                out.save(f, "%s_%d.png" % (key, i))
                files.append("art/%s_%d.png" % (key, i))
                if i == int(round(default_norm(params, key) * (c["n"] - 1))):
                    prev.alpha_composite(f.convert("RGBA"), (int(c["cx"] - c["w"] / 2), int(c["cy"] - c["h"] / 2)))
            out.add('picture x=%d y=%d w=%d h=%d key=%s files="%s"' % (c["cx"] - c["w"] // 2, c["cy"] - c["h"] // 2 + Y_OFF, c["w"], c["h"], key, ",".join(files)))
            out.add('enum_h cx=%d cy=%d label="" key=%s options="%s" sw=%d sh=%d img=art/clear.png img_on=art/clear.png' %
                    (c["cx"], c["cy"] + Y_OFF, key, ",".join([" "] * c["n"]), c["sw"], c["sh"]))
        elif k == "field":
            # the voices' dots: each of the ten meters draws one dot, on a clear picture over the glass (frame 0 is empty)
            w, h, n = c["w"], c["h"], 49
            frames = []
            for i in range(n):
                fr = Image.new("RGBA", (w * SS, h * SS), (0, 0, 0, 0))
                if i:
                    at = (i / (n - 1) - 0.02) / 0.98
                    cxd = (14 + max(0.0, min(1.0, at)) * (w - 28)) * SS
                    cyd = h * SS / 2
                    glow = Image.new("RGBA", fr.size, (0, 0, 0, 0))
                    ImageDraw.Draw(glow).ellipse((cxd - 17 * SS, cyd - 17 * SS, cxd + 17 * SS, cyd + 17 * SS), fill=(232, 110, 40, 150))
                    fr.alpha_composite(glow.filter(ImageFilter.GaussianBlur(7 * SS)))
                    ImageDraw.Draw(fr).ellipse((cxd - 9 * SS, cyd - 9 * SS, cxd + 9 * SS, cyd + 9 * SS), fill=(255, 150, 70, 255))
                frames.append(fr.resize((w, h), Image.LANCZOS))
            strip = Image.new("RGBA", (w, h * n), (0, 0, 0, 0))
            for i, f in enumerate(frames):
                strip.paste(f, (0, i * h))
            out.save(strip, "field.png")
            for j in range(1, 11):
                out.add('meter cx=%d cy=%d w=%d h=%d key=dot_%d strip=art/field.png frames=%d' % (c["cx"], c["cy"] + Y_OFF, w, h, j, n))
        elif k == "readout":
            out.add('readout cx=%d cy=%d w=%d h=%d label="" key=%s tsize=%d tcolor=ff9a3c talign=center' %
                    (c["cx"], c["cy"] + Y_OFF, c["w"], c["h"], key, c.get("tsize", 28)))
        elif k == "meter":
            out.add('meter cx=%d cy=%d w=%d h=%d key=%s strip=art/%s frames=%d' % (c["cx"], c["cy"] + Y_OFF, c["w"], c["h"], key, c["strip"], c["frames"]))
    prev.convert("RGB").save(os.path.join(preview, t.name.lower() + ".png"))
    tile = os.path.join(out.art, "tile.png")
    if not os.path.exists(tile):
        # the plugin browser's tile: from the first tab (the pedal's tabs.TILE_BOX, else BBD-104's DELAY section), halved
        import tabs
        prev.convert("RGB").crop(getattr(tabs, "TILE_BOX", (20, 30, 560, 250))).resize((270, 110), Image.LANCZOS).save(tile)
    final_bg.save(os.path.join(out.art, t.name.lower().replace(" ", "_") + ".png"), optimize=True)


def wheel_sprite(w, h, v):
    """The MODULATION wheel at v (0 back .. 1 forward): its ribbed ivory edge, the dot that travels."""
    s = SS
    im = Image.new("RGBA", (w * s, h * s), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    pad = 5 * s
    d.rounded_rectangle((0, 0, w * s - 1, h * s - 1), radius=8 * s, fill=(6, 6, 6, 255), outline=(60, 58, 54, 255), width=s)
    inner = (pad, pad, w * s - pad, h * s - pad)
    body = Image.new("RGB", (inner[2] - inner[0], inner[3] - inner[1]))
    bd = ImageDraw.Draw(body)
    bw_ = body.width
    for x in range(bw_):
        u = (x + 0.5) / bw_
        sh = 0.55 + 0.45 * math.sin(math.pi * u)
        bd.line([(x, 0), (x, body.height)], fill=(int(226 * sh), int(220 * sh), int(200 * sh)))
    rib = 11 * s
    off = (v * 2.0 * rib * 8) % rib
    for y in range(-rib, body.height + rib, rib):
        yy = int(y + off)
        bd.line([(0, yy), (bw_, yy)], fill=(70, 66, 56), width=max(1, s))
        bd.line([(0, yy + s), (bw_, yy + s)], fill=(255, 250, 236), width=max(1, s))
    mask = Image.new("L", body.size, 0)
    ImageDraw.Draw(mask).rounded_rectangle((0, 0, body.width - 1, body.height - 1), radius=6 * s, fill=255)
    # roll the ends of the wheel dark
    fade = Image.linear_gradient("L").resize(body.size)
    fade = ImageChops.multiply(fade, ImageChops.invert(fade)).point(lambda p: min(255, p * 4))
    body = ImageChops.multiply(body, Image.merge("RGB", (fade.point(lambda p: 90 + p * 165 // 255),) * 3))
    im.paste(body, (inner[0], inner[1]), mask)
    # the dot
    top, bot = inner[1] + 12 * s, inner[3] - 12 * s
    y = bot - v * (bot - top)
    d.ellipse((w * s / 2 - 4 * s, y - 4 * s, w * s / 2 + 4 * s, y + 4 * s), fill=(14, 12, 10, 255))
    return im


def ivory_rocker(w, on):
    """The ivory rocker modelled: a black bezel, the cap in two halves tilted about a ridge in the middle, the raised half lit
    along its top and bright, the pressed half sunk, shaded toward the pivot and in the raised half's shadow. On = the right
    half pressed. Returns the sprite at SS with the same 9-px glow margin as the pictures."""
    import numpy as np
    s = SS
    W, H = w * s, int(round(w * 0.40)) * s
    pad = 9 * s
    im = Image.new("RGBA", (W + 2 * pad, H + 2 * pad), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    # bezel: a dark frame with a faint lit lower lip
    d.rounded_rectangle((pad, pad, pad + W - 1, pad + H - 1), radius=6 * s, fill=(14, 13, 12, 255))
    d.rounded_rectangle((pad + s, pad + s, pad + W - 1 - s, pad + H - 1 - s), radius=5 * s, outline=(62, 58, 52, 255), width=s)
    b = 5 * s
    cx0, cy0, cx1, cy1 = pad + b, pad + b, pad + W - b, pad + H - b
    cw, ch = cx1 - cx0, cy1 - cy0
    x = np.linspace(0, 1, cw)[None, :].repeat(ch, 0)
    y = np.linspace(0, 1, ch)[:, None].repeat(cw, 1)
    u = 1 - x if not on else x          # u = 0 at the raised end, 1 at the pressed end
    ivory = np.array([244, 237, 216], np.float32)
    shade = np.where(u < 0.5,
                     1.04 - 0.16 * (u / 0.5) ** 1.4,                  # raised: bright at its end, a little darker toward the ridge
                     0.62 + 0.14 * ((u - 0.5) / 0.5))                 # pressed: sunk, darkest at the ridge
    # the raised half's shadow on the pressed half, next to the ridge
    sh = np.clip(1 - (u - 0.5) / 0.14, 0, 1) * (u >= 0.5)
    shade = shade * (1 - 0.30 * sh)
    # light from above: the top edge brighter, the bottom edge darker
    shade = shade * (1.06 - 0.16 * y)
    # the ridge: a thin highlight on the raised side of the pivot
    rid = np.exp(-((u - 0.5) * cw / (1.2 * s)) ** 2) * (u < 0.5 + 0.5 / cw * 2)
    rgb = ivory[None, None, :] * shade[..., None]
    rgb = rgb + (255 - rgb) * (0.55 * rid)[..., None]
    # a lit top edge on the raised half, a dark lip on the pressed half
    top = np.exp(-(y * ch / (1.6 * s)) ** 2)
    rgb = rgb + (255 - rgb) * (0.6 * top * (u < 0.5))[..., None]
    rgb = rgb * (1 - 0.35 * top * (u >= 0.5))[..., None]
    cap = Image.fromarray(np.clip(rgb, 0, 255).astype(np.uint8), "RGB").convert("RGBA")
    mask = Image.new("L", (cw, ch), 0)
    ImageDraw.Draw(mask).rounded_rectangle((0, 0, cw - 1, ch - 1), radius=3 * s, fill=255)
    cap.putalpha(mask)
    im.alpha_composite(cap, (cx0, cy0))
    # the pivot groove
    gx = cx0 + cw // 2
    d.line([(gx, cy0), (gx, cy1)], fill=(60, 54, 44, 200), width=max(1, s))
    return im


# rocker images
def rocker_img(color, on, w, vertical=False, flip_vertical_on=True):
    """On: the picture bright and saturated with a glow; off: the same cap sunk dark and dull, so the state reads at a glance."""
    if color == "ivory":
        im = ivory_rocker(w, on)
        return im.rotate(90, expand=True) if vertical else im
    base = asset("rocker-orange" if color == "orange" else "rocker-blue")
    if color == "ivory":
        base = tint_ivory(asset("rocker-blue"))
    base = base.resize((w * SS, max(1, round(base.height * w * SS / base.width))), Image.LANCZOS)
    if not on:
        base = ImageOps.mirror(base)
    a = base.getchannel("A")
    rgb = base.convert("RGB")
    if on:
        rgb = ImageEnhance.Color(rgb).enhance(1.25)
        rgb = ImageEnhance.Brightness(rgb).enhance(1.18)
    else:
        rgb = ImageEnhance.Color(rgb).enhance(0.75)
        rgb = ImageEnhance.Brightness(rgb).enhance(0.66)
    cap = rgb.copy()
    cap.putalpha(a)
    pad = 9 * SS
    im = Image.new("RGBA", (cap.width + 2 * pad, cap.height + 2 * pad), (0, 0, 0, 0))
    if on and color != "ivory":
        glow_c = (255, 120, 40) if color == "orange" else (70, 150, 255)
        gl = Image.new("RGBA", im.size, glow_c + (0,))
        ga = Image.new("L", im.size, 0)
        ga.paste(a.point(lambda v: v * 170 // 255), (pad, pad))
        gl.putalpha(ga.filter(ImageFilter.GaussianBlur(5 * SS)))
        im.alpha_composite(gl)
    im.alpha_composite(cap, (pad, pad))
    if not on:
        ImageDraw.Draw(im).rounded_rectangle((pad, pad, pad + cap.width - 1, pad + cap.height - 1), radius=4 * SS, outline=(0, 0, 0, 200), width=SS)
    if vertical:
        im = im.rotate(90, expand=True)
    return im


def add_rocker(t, key, cx, cy, color, w=88, vertical=False, name=None, pad=10):
    spr = lambda st: rocker_img(color, st, w, vertical)
    sp = spr(1)
    cw, ch = even(sp.width / SS) + 2 * pad, even(sp.height / SS) + 2 * pad
    # the opening's shadow in the background
    t.hi.alpha_composite(shadow(t.hi.size, ((cx - sp.width / SS / 2) * SS, (cy - sp.height / SS / 2) * SS, (cx + sp.width / SS / 2) * SS, (cy + sp.height / SS / 2) * SS), 3, 120, (0, 2), False))
    t.controls.append(dict(kind="pair", key=key, cx=cx, cy=cy, w=cw, h=ch, draw=spr))
    if name:
        for i, ln in enumerate(name.split("\n")[::-1]):
            t.text(cx, cy - sp.height / SS / 2 - 12 - i * 15, ln, 14, True, INK)


def jack(t, cx, cy, d=40):
    im = asset("jack").resize((d * SS, d * SS), Image.LANCZOS)
    t.hi.alpha_composite(shadow(t.hi.size, ((cx - d / 2) * SS, (cy - d / 2) * SS, (cx + d / 2) * SS, (cy + d / 2) * SS), 3, 130))
    t.put(im, cx, cy)


def toggle_sprite(which, w, rot=0):
    im = asset("toggle-" + which)
    im = im.crop(im.getbbox())
    sp = im.resize((w * SS, max(1, round(im.height * w * SS / im.width))), Image.LANCZOS)
    if rot:
        sp = sp.rotate(rot, expand=True, resample=Image.BICUBIC)
    return sp


def build(root):
    params = {p["key"]: p for p in json.load(open(os.path.join(root, "params.json")))["params"]}
    out = Out(root)
    preview = os.path.join(root, "preview")
    os.makedirs(preview, exist_ok=True)
    Image.new("RGBA", (4, 4), (0, 0, 0, 0)).save(os.path.join(out.art, "clear.png"))
    out.add("# generated by skin/make_skin.py: CA-72's pictures and typeface, drawn for the MPC's 1280x628 plugin area.\n"
            "theme_bg=0e0d0c\ntheme_panel=0e0d0c\ntheme_ink=e8e2d0\ntheme_ink_dim=8f8878\ntheme_accent=e8862b\n"
            "theme_accent_hi=ffb15c\ntheme_lcd=0e0d0c\ntheme_seg_active=0e0d0c\ntheme_seg_inactive=0e0d0c\n"
            "theme_seg_active_tx=0e0d0c\ntheme_box=0e0d0c")
    import tabs
    for build_tab in tabs.ALL:
        t = build_tab(params, out)
        render_controls_with_lines(t, out, params, preview)
    open(os.path.join(root, "layout.conf"), "w").write("\n".join(out.layout) + "\n")


def render_controls_with_lines(t, out, params, preview):
    out.add("\n[tab %s]\nart file=art/%s.png fit=stretch" % (t.name, t.name.lower().replace(" ", "_")))
    render_controls(t, out, params, preview)
    for l in t.lines:
        out.add(l)
    out.add('qlinks "%s" = %s' % (t.name, ",".join(t.qlinks)))


if __name__ == "__main__":
    sys.path.insert(0, HERE)
    import make_skin
    make_skin.build(sys.argv[1])
