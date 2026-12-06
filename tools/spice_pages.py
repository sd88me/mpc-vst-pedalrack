"""Whole-page skins for the units that came from Analog Spice (DST-1, TS808, VCF-PROFIT, VCF-JUNO, VCF-101): each unit is its own self-contained
piece of hardware across the MPC's 1280 x 628 plugin area, in its own style and with its own parts (not the series' Moog face).

  DST-1, TS808   the whole compact pedal on the pedalboard (tools/blender/<slug>_page.py, rendered by tools/blender/render_pages.sh); the
                 footswitch is BYPASS, the pedal's own LED its lamp. SETUP: the bare board, the pedal's own knobs on gaffer-tape labels.
  the filters    one full-height rack plate in the unit's finish (Analog Spice's tools/blender/flat.py from the spec drawn here): the unit's
                 panel along the bottom as before, and above it its INPUT / MIX section, the name printed on the plate and an EFFECT section
                 (the unit's own switch and a lamp). SETUP: the same plate with OUTPUT, QUALITY, CHANNELS and NOTES sections.

The drawing uses Analog Spice's skin code as it was before the consolidation (plugin-chain/skin/pages.py at 93b313e~1: its plates, knobs,
faders, switches and print), from a checkout of that commit: ANALOGSPICE_PAGES (default ~/mpc-vst-analogspice-pages;
`git -C ~/mpc-vst-analogspice worktree add --detach ~/mpc-vst-analogspice-pages 93b313e~1`). The results are stored like the panels
(common/skin/assets/spice/<name>/, tools/spice_panel.py), so the skins build without either.

  python3 tools/spice_pages.py [name ...]        names: dst1 ts808 four_pole juno mono (each makes <name>_page, <name>_setup and <name>_blank, the bare plate or board)
  SAMPLES=64 for the plates' Blender render; the pedals' renders must be in build/bl_<slug>/ first (tools/blender/render_pages.sh)."""
import json
import math
import os
import subprocess
import sys

from PIL import Image, ImageDraw, ImageFilter

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import spice_panel as sp  # noqa: E402

AS = os.environ.get("ANALOGSPICE_PAGES", os.path.expanduser("~/mpc-vst-analogspice-pages"))
SKIN = os.path.join(AS, "plugin-chain", "skin")
W, H = 1280, 628
LOW = H - 350           # the unit's panel: along the bottom, as Analog Spice shows it
INK = (236, 236, 232)
NF = 33


def pages():
    sp.AS, sp.SKIN = AS, SKIN
    return sp.pages()


class In:
    """Run inside Analog Spice's skin folder (its drawers open their pictures by relative paths)."""
    def __enter__(self):
        self.cwd = os.getcwd()
        os.chdir(SKIN)

    def __exit__(self, *a):
        os.chdir(self.cwd)


# ------------------------------------------------------------------------------------------------ the filters: one tall plate
PLATES = {   # name: (drawer of its panel, paint, seed, grain, mottle, title, subtitle)
    "four_pole": ("four_pole_panel", (0.075, 0.075, 0.08), 21, 0.05, 0.06, "VCF-PROFIT", "FOUR POLE FILTER"),
    "juno": ("juno_panel", (0.20, 0.20, 0.21), 27, 0.035, 0.04, "VCF-JUNO", "FILTER"),
    "mono": ("mono_panel", (0.33, 0.33, 0.32), 25, 0.035, 0.04, "VCF-101", "FILTER"),
}
SLOTS = [(x, y, 30, 15) for y in (58, H - 58) for x in (20, W - 20)]


def plate(P, pg, name):
    _, col, seed, grain, mottle = PLATES[name][:5]
    P.rack_plate(pg, 0, H, lambda w, h, ss: P.R.paint(w, h, col, seed=seed, grain=grain, mottle=mottle, ss=ss), ears=False, slots=SLOTS, paint=col)
    for (x, y, _, _) in SLOTS:
        pg.screw(x, y, 7, "phillips")


def lower(P, pg, name):
    """The unit's own panel at LOW, on this plate (its 350 px plate left out)."""
    keep = P.black_plate, P.plate_with_ears
    P.black_plate = P.plate_with_ears = lambda *a, **k: None
    try:
        getattr(P, PLATES[name][0]).__wrapped__(pg, LOW)
    finally:
        P.black_plate, P.plate_with_ears = keep


def title(P, pg, name, cx, cy, ink=INK):
    t, sub = PLATES[name][5:7]
    pg.text(cx, cy, t, 34, ink, path=P.FL, track=0.12)
    pg.text(cx, cy + 40, sub, 13, ink, path=P.FL, track=0.3)


def db_labels(lo, hi, step=6):
    return [("+" if v > 0 else "") + str(v) for v in range(lo, hi + 1, step)]


def fp_knobs(P):
    return P.strip_frames(os.path.join(P.RENDERED, "knobs", "prophet.png"), NF)


def fp_switch(P):
    p5 = P.port("p5")
    return [p5.switch_sprite(48, st).resize((48, 48), Image.LANCZOS) for st in (False, True)]


def fp_knob(P, pg, key, cx, cy, labels, ticks, lab, default):
    pg.dial_scale(cx, cy, 43, labels, a0=-150, a1=150, size=11, ticks=ticks, tick_len=5, path=P.FL, lr=58)
    pg.part(key, cx, cy, None, None, "knob", default, angles=(-150, 150), frames=fp_knobs(P))
    pg.text(cx, cy + 80, lab, 13, INK, path=P.FL, track=0.1)


def fp_two(P, pg, key, cx, cy, top, bottom, lab, default=0):
    """The polysynth's square switch (as REV): value 0 shows the first picture; its two names above and below."""
    pg.text(cx, cy - 62, top, 12, INK, path=P.FL)
    pg.text(cx, cy + 60, bottom, 12, INK, path=P.FL)
    pg.part(key, cx, cy, None, None, "state", default, n=2, zones="vertical", frames=fp_switch(P))
    pg.text(cx, cy + 80 + 22, lab, 13, INK, path=P.FL, track=0.1) if lab else None


def four_pole_page(P, pg):
    plate(P, pg, "four_pole")
    cy = 142
    P.section_box(pg, 78, 470, 34, 250, "INPUT")
    fp_knob(P, pg, "IN", 190, cy, db_labels(-12, 24), 13, "INPUT", 11)
    fp_knob(P, pg, "MIX", 360, cy, [str(i) for i in range(11)], 21, "MIX", NF - 1)
    title(P, pg, "four_pole", 668, cy - 20)
    P.section_box(pg, 874, 1202, 34, 250, "EFFECT")
    pg.part("BYP", 1038, cy, None, None, "state", 1, n=2, zones="vertical", frames=fp_switch(P))   # its own LED is the lamp
    pg.text(1038, cy + 80, "BYPASS", 13, INK, path=P.FL, track=0.1)
    lower(P, pg, "four_pole")


def four_pole_setup(P, pg):
    plate(P, pg, "four_pole")
    cy = 160
    P.section_box(pg, 78, 470, 34, 300, "OUTPUT")
    fp_knob(P, pg, "OUT", 274, cy, db_labels(-24, 12), 13, "LEVEL", 21)
    P.section_box(pg, 482, 862, 34, 300, "QUALITY")
    fp_two(P, pg, "QUAL", 672, cy, "x2 BEST", "x1 LIGHT", None)
    P.section_box(pg, 874, 1202, 34, 300, "CHANNELS")
    fp_two(P, pg, "CH", 1038, cy, "STEREO", "MONO", None)
    P.section_box(pg, 78, 1202, 326, 594, "NOTES")


# the polysynth: red section bars, faders with white-lined caps, the MODEL rocker
def juno_bar(P, pg, a, b, name, y=14):
    import numpy as np
    bar = P.R.Part(int(b - a), 26)
    bar.put(np.ones_like(bar.H), 2.0, (128 / 255, 14 / 255, 18 / 255), 0.25, 20)
    pg.paste(P.R.shade(bar, shadow=None), a, y)
    pg.text((a + b) / 2, y + 13, name, 14, (245, 245, 245), path=P.FL, track=0.12, force=True)


def juno_fader(P, pg, key, cx, top, travel, lab, default, hi="", lo=""):
    ink = (232, 232, 228)
    pg.text(cx, top - 26, lab, 12, ink, path=P.FL, track=0.08)
    P.fader_scale(pg, cx, top, travel, (200, 200, 196))
    if hi:
        pg.text(cx + 36, top + 13, hi, 10, ink, path=P.FL, anchor="lm", track=0)
        pg.text(cx + 36, top + 13 + travel, lo, 10, ink, path=P.FL, anchor="lm", track=0)
    jr = P.port("jr")
    cv = Image.new("RGBA", (jr.S(90), jr.S(60)), (0, 0, 0, 0))
    jr.cap(cv, 45, 30)
    capimg = cv.resize((58, 38), Image.LANCZOS)
    sl = P.R.shade(P.R.fader_slot(travel + 20, 8), shadow=None)
    pg.paste(sl, cx - sl.size[0] / 2, top + 3)
    frames = []
    for i in range(NF):
        f = Image.new("RGBA", (58, travel + 38), (0, 0, 0, 0))
        f.alpha_composite(capimg, (0, int(round((1 - i / (NF - 1)) * travel))))
        frames.append(f)
    pg.part(key, cx, top + 13 + travel / 2, None, None, "fader", default, frames=frames)


def juno_rocker(P, pg, key, cx, cy, left, right, lab, default=0):
    ink = (232, 232, 228)
    pg.text(cx, cy - 38, lab, 12, ink, path=P.FL, track=0.1)
    pg.text(cx - 25, cy + 32, left, 11, ink, path=P.FL)
    pg.text(cx + 27, cy + 32, right, 11, ink, path=P.FL)
    jr = P.port("jr")
    fr = []
    for st in (0, 1):
        cv = Image.new("RGBA", (jr.S(150), jr.S(80)), (0, 0, 0, 0))
        jr.rocker(cv, 75, 40, st, 2, horizontal=True, length=110)
        fr.append(cv.resize((96, 51), Image.LANCZOS))
    pg.part(key, cx, cy, None, None, "state", default, n=2, zones="horizontal", frames=fr)


def juno_page(P, pg):
    plate(P, pg, "juno")
    juno_bar(P, pg, 56, 380, "INPUT")
    juno_fader(P, pg, "IN", 148, 92, 136, "INPUT", 11, "+24", "-12")
    juno_fader(P, pg, "MIX", 313, 92, 136, "MIX", NF - 1, "10", "0")
    title(P, pg, "juno", 643, 118, (232, 232, 228))
    juno_bar(P, pg, 906, 1224, "EFFECT")
    juno_rocker(P, pg, "BYP", 1000, 150, "OFF", "ON", "BYPASS", 1)
    pg.text(1150, 112, "ON", 12, (232, 232, 228), path=P.FL, track=0.1)
    lower(P, pg, "juno")


def juno_setup(P, pg):
    plate(P, pg, "juno")
    juno_bar(P, pg, 56, 380, "OUTPUT")
    juno_fader(P, pg, "OUT", 218, 92, 160, "LEVEL", 21, "+12", "-24")
    juno_bar(P, pg, 386, 800, "QUALITY")
    juno_rocker(P, pg, "QUAL", 593, 170, "x2", "x1", "OVERSAMPLING")
    juno_bar(P, pg, 806, 1224, "CHANNELS")
    juno_rocker(P, pg, "CH", 1015, 170, "ST", "MONO", "CIRCUITS")
    juno_bar(P, pg, 56, 1224, "NOTES", 318)


# the monosynth: grooved sections, faders with striped caps, slide switches
def mono_section(P, pg, a, b, name, y0, y1):
    pg.lines([(a + 6, y0, b - 6, y0), (a + 6, y1, b - 6, y1)], (24, 24, 24), 2.4)
    pg.text((a + b) / 2, y0 + 16, name, 13, (232, 232, 228), path=P.FL, track=0.18)


def mono_fader(P, pg, key, cx, top, travel, lab, default, colour="orange", hi="", lo=""):
    ink = (232, 232, 228)
    mt = P.port("mt")
    name = mt.fader_strip(colour, travel)
    l, tt, r_, b = mt.STRIP_PAD
    fh = tt + travel + b
    st = Image.open(os.path.join(mt.OUT, name)).convert("RGBA")
    n = st.size[1] // fh
    frames = [st.crop((0, round(i * (n - 1) / (NF - 1)) * fh, l + r_, (round(i * (n - 1) / (NF - 1)) + 1) * fh)) for i in range(NF)]
    c0 = sum(frames[0].getbbox()[1::2]) / 2
    c1 = sum(frames[-1].getbbox()[1::2]) / 2
    ctr = c0 - c1
    ytop = top + 13
    pg.text(cx, top - 30, lab, 12, ink, path=P.FL, track=0.1)
    P.fader_scale(pg, cx, top, ctr, ink)
    if hi:
        pg.text(cx + 36, top + 13, hi, 10, ink, path=P.FL, anchor="lm", track=0)
        pg.text(cx + 36, top + 13 + ctr, lo, 10, ink, path=P.FL, anchor="lm", track=0)
    sl = P.R.shade(P.R.fader_slot(int(ctr) + 20, 8), shadow=None)
    pg.paste(sl, cx - sl.size[0] / 2, ytop - 14)
    pg.part(key, cx - l + (l + r_) / 2, ytop - c1 + fh / 2, None, None, "fader", default, frames=frames)


def mono_slide(P, pg, key, cx, cy, left, right, lab, default=0):
    ink = (232, 232, 228)
    pg.text(cx, cy - 36, lab, 12, ink, path=P.FL, track=0.1)
    pg.text(cx - 52, cy, left, 11, ink, path=P.FL, anchor="rm", track=0)
    pg.text(cx + 52, cy, right, 11, ink, path=P.FL, anchor="lm", track=0)
    fr = [P.R.shade(P.R.slide_switch(84, 30, i, 2, horizontal=True, lever=0.15), shadow=(1.5, 3, 2.5, 0.5)) for i in range(2)]
    pg.part(key, cx, cy, None, None, "state", default, n=2, zones="horizontal", frames=fr)


def mono_page(P, pg):
    plate(P, pg, "mono")
    mono_section(P, pg, 60, 320, "INPUT", 16, 262)
    mono_fader(P, pg, "IN", 125, 76, 200, "INPUT", 11, "orange", "+24", "-12")
    mono_fader(P, pg, "MIX", 255, 76, 200, "MIX", NF - 1, "orange", "10", "0")
    title(P, pg, "mono", 620, 118, (232, 232, 228))
    mono_section(P, pg, 900, 1220, "EFFECT", 16, 262)
    mono_slide(P, pg, "BYP", 1010, 150, "OFF", "ON", "BYPASS", 1)
    pg.text(1150, 112, "ON", 12, (232, 232, 228), path=P.FL, track=0.1)
    lower(P, pg, "mono")


def mono_setup(P, pg):
    plate(P, pg, "mono")
    mono_section(P, pg, 60, 380, "OUTPUT", 16, 300)
    mono_fader(P, pg, "OUT", 220, 80, 235, "LEVEL", 21, "orange", "+12", "-24")
    mono_section(P, pg, 400, 800, "QUALITY", 16, 300)
    mono_slide(P, pg, "QUAL", 600, 170, "x4", "x2", "OVERSAMPLING")
    mono_section(P, pg, 820, 1220, "CHANNELS", 16, 300)
    mono_slide(P, pg, "CH", 1020, 170, "STEREO", "MONO", "CIRCUITS")
    mono_section(P, pg, 60, 1220, "NOTES", 322, 612)


def blank(name):
    return lambda P, pg: plate(P, pg, name)


DRAW = {("four_pole", "blank"): blank("four_pole"), ("juno", "blank"): blank("juno"), ("mono", "blank"): blank("mono"),
        ("four_pole", "page"): four_pole_page, ("four_pole", "setup"): four_pole_setup, ("juno", "page"): juno_page, ("juno", "setup"): juno_setup,
        ("mono", "page"): mono_page, ("mono", "setup"): mono_setup}


def blender_plate(name, kind, spec):
    """The plate, its print, lines and screws through Analog Spice's flat.py (here as tools/blender/flat.py), 628 px tall."""
    out = os.path.join(ROOT, "build", "bl_%s_%s" % (name, kind))
    os.makedirs(out, exist_ok=True)
    js = os.path.join(out, "spec.json")
    json.dump(spec, open(js, "w"), indent=0)
    f1 = os.environ.get("FONTS", os.path.expanduser("~/mpc-vst-mono101/tools/fonts"))
    f2 = os.environ.get("FONTS2", os.path.expanduser("~/mpc-vst-profit5/skin/fonts"))
    rel = os.path.relpath(out, ROOT)
    cmd = ["docker", "run", "--rm", "-u", str(os.getuid()), "-e", "SCALE=2", "-e", "PH=%d" % H, "-v", "%s:/w" % ROOT, "-v", "%s:/fonts:ro" % f1,
           "-v", "%s:/fonts2:ro" % f2, "analogspice-blender", "blender", "-b", "-P", "tools/blender/flat.py", "--", "/w/" + rel, "bg",
           os.environ.get("SAMPLES", "64"), "/w/%s/spec.json" % rel, name]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if "done" not in r.stdout:
        sys.exit(r.stdout[-2000:] + r.stderr[-2000:])
    im = Image.open(os.path.join(out, "%s_bg.png" % name)).convert("RGB")
    return im.resize((W, H), Image.LANCZOS).convert("RGBA")


def filter_store(name, kind):
    P = pages()
    with In():
        ex = P.Page(transparent=True, mode="export", y0=0)
        DRAW[(name, kind)](P, ex)
        bg = blender_plate(name, kind, ex.spec)
        pg = P.Page(transparent=True, mode="over", y0=0)
        pg.im.alpha_composite(bg)
        DRAW[(name, kind)](P, pg)
        parts = sp.parts_of(P, pg)
    return sp.save("%s_%s" % (name, kind), pg.im, parts)


# ------------------------------------------------------------------------------------------------ the pedals: the whole pedal on the board
PEDALS = {
    # slug: S, photo px -> page px, knobs {part: (photo x, y, size)}, led (photo), the footswitch's tap box (page px: cx, cy, w, h)
    "dst1": dict(px=lambda x: 640 + 0.62 * (x - 257), py=lambda y: 31 + 0.62 * y,
                 knobs={"K4": (140, 110, "big"), "K3": (375, 110, "big"), "K5": (258, 200, "small")}, angles=(-144, 144), led=(258, 52),
                 pad=(642, 462, 266, 184), defaults={"K4": 16, "K3": 16, "K5": 22}),
    "ts808": dict(px=lambda x: 640 + 0.8 * (x - 432), py=lambda y: 30 + 0.8 * (y - 412),
                  knobs={"K3": (310, 515, "big"), "K5": (540, 505, "big"), "K4": (428, 605, "big")}, angles=(-135, 135), led=(430, 448),
                  pad=(640, 432, 330, 316), defaults={"K3": 16, "K5": 16, "K4": 16}),
}


def pedal_frames(P, slug, size, angles=None):
    """The pedal's own knob: DST-1 the Moog-style picture knob Analog Spice gave it (moog_knob_frames, scaled to the page), TS808 its Blender
    knob (build/bl_ts808/knob strip). angles: those positions only (a selector), else the 33 of a knob."""
    a0, a1 = PEDALS[slug]["angles"]
    if slug == "dst1":
        return P.moog_knob_frames(83 if size == "big" else 62, angles or P.knob_angles(a0, a1))
    src = os.path.join(ROOT, "build", "bl_ts808")
    fr = [Image.open(os.path.join(src, "knob_%02d.png" % i)).convert("RGBA") for i in range(NF)]
    fr = [f.resize((f.width // 2, f.height // 2), Image.LANCZOS) for f in fr]
    # as Analog Spice's collect.py: a round fade at the frame's edge so the low light's shadow never ends in a straight line
    w = fr[0].width
    edge = Image.new("L", (w, w), 0)
    ImageDraw.Draw(edge).ellipse((w * 0.13, w * 0.13, w * 0.87, w * 0.87), fill=255)
    edge = edge.filter(ImageFilter.GaussianBlur(w * 0.02))
    from PIL import ImageChops
    for f in fr:
        f.putalpha(ImageChops.multiply(f.getchannel("A"), edge))
    if not angles:
        return fr
    return [fr[min(range(NF), key=lambda i: abs(a0 + (a1 - a0) * i / (NF - 1) - a))] for a in angles]


def pedal_page(slug):
    P = pages()
    d = PEDALS[slug]
    bg = Image.open(os.path.join(ROOT, "build", "bl_" + slug, slug + "_bg.png")).convert("RGB").resize((W, H), Image.LANCZOS).convert("RGBA")
    parts = []
    with In():
        for key, (x, y, size) in d["knobs"].items():
            fr = pedal_frames(P, slug, size)
            parts.append(dict(key=key, cx=d["px"](x), cy=d["py"](y), w=fr[0].width, h=fr[0].height, kind="knob", frames=fr, default=d["defaults"][key]))
    cx, cy, w, h = d["pad"]
    clear = Image.new("RGBA", (w, h), (0, 0, 0, 3))   # the footswitch: tapped where it is drawn (alpha >= 3 gives the picture a touch area)
    parts.append(dict(key="BYP", cx=cx, cy=cy, w=w, h=h, kind="state", frames=[clear, clear], default=1))
    return sp.save(slug + "_page", bg, parts)


def tape(w, h, seed=0):
    """A strip of white cloth gaffer tape: torn ends, a little sheen and weave."""
    import random
    rnd = random.Random(seed)
    S = 2
    im = Image.new("RGBA", (w * S, h * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    pts = [(0, 0)]
    for i in range(1, 7):
        pts.append((rnd.uniform(0, 4) * S, h * S * i / 7))
    pts.append((0, h * S))
    right = [(w * S - rnd.uniform(0, 4) * S, h * S * (7 - i) / 7) for i in range(8)]
    d.polygon(pts + right, fill=(226, 224, 216, 255))
    sheen = Image.new("L", im.size, 0)
    ImageDraw.Draw(sheen).rectangle((0, 0, w * S, h * S * 0.35), fill=40)
    hi = Image.new("RGBA", im.size, (255, 255, 255, 0))
    hi.putalpha(sheen.filter(ImageFilter.GaussianBlur(4 * S)))
    a = im.getchannel("A")
    im.alpha_composite(hi)
    im.putalpha(a)
    for y in range(0, h * S, 3 * S):
        ImageDraw.Draw(im).line((0, y, w * S, y), fill=(200, 198, 190, 60))
    im.putalpha(a)
    im = im.resize((w, h), Image.LANCZOS)
    sh = Image.new("RGBA", (w + 16, h + 16), (0, 0, 0, 0))
    m = Image.new("L", sh.size, 0)
    m.paste(im.getchannel("A"), (8, 10))
    sh.putalpha(m.filter(ImageFilter.GaussianBlur(3)).point(lambda v: v * 0.6))
    sh.alpha_composite(im, (8, 8))
    return sh


def marker(im, x, y, s, size, anchor="mm", col=(28, 28, 30)):
    """Black marker on the tape."""
    from PIL import ImageFont
    f = ImageFont.truetype(os.path.join(ROOT, "common", "skin", "assets", "fonts", "LiberationSans-Bold.ttf"), size * 2)
    lay = Image.new("RGBA", (im.width * 2, im.height * 2), (0, 0, 0, 0))
    ImageDraw.Draw(lay).text((x * 2, y * 2), s, font=f, fill=col + (235,), anchor=anchor)
    lay = lay.filter(ImageFilter.GaussianBlur(0.6)).resize(im.size, Image.LANCZOS)
    im.alpha_composite(lay)


SETUP_COLS = (230, 490, 790, 1050)   # INPUT, OUTPUT, QUALITY, CHANNELS
SETUP_ROW = 190
CARD = (110, 330, 1170, 600)         # the notes card


def pedal_setup(slug):
    P = pages()
    d = PEDALS[slug]
    bg = Image.open(os.path.join(ROOT, "build", "bl_" + slug, "board", slug + "_bg.png")).convert("RGB").resize((W, H), Image.LANCZOS).convert("RGBA")
    labels = (("INPUT", "-12  0  +12  +24"), ("OUTPUT", "-24  -12  0  +12"),
              ("QUALITY", "x4    x2    x1"), ("CHANNELS", "STEREO   MONO"))
    for i, (cx, (lab, scale)) in enumerate(zip(SETUP_COLS, labels)):
        t = tape(170, 40, i)
        bg.alpha_composite(t, (cx - t.width // 2, 70 - t.height // 2))
        marker(bg, cx, 70, lab, 20)
        t = tape(190, 30, i + 10)
        bg.alpha_composite(t, (cx - t.width // 2, 300 - t.height // 2))
        marker(bg, cx, 300, scale, 14)
    # the notes: a card taped to the board
    x0, y0, x1, y1 = CARD
    sh = Image.new("RGBA", bg.size, (0, 0, 0, 0))
    ImageDraw.Draw(sh).rectangle((x0 + 4, y0 + 8, x1 + 4, y1 + 8), fill=(0, 0, 0, 170))
    bg.alpha_composite(sh.filter(ImageFilter.GaussianBlur(8)))
    ImageDraw.Draw(bg).rectangle((x0, y0, x1, y1), fill=(234, 230, 218, 255))
    for (tx, ty, s) in ((x0 + 10, y0 - 4, 20), (x1 - 100, y0 - 4, 21), (x0 + 10, y1 - 26, 22), (x1 - 100, y1 - 26, 23)):
        t = tape(90, 30, s)
        bg.alpha_composite(t, (tx - 8, ty - 8))
    marker(bg, (x0 + x1) // 2, y0 + 30, slug.upper().replace("DST1", "DST-1") + "  NOTES", 20)
    parts = []
    with In():
        for key, cx in (("IN", SETUP_COLS[0]), ("OUT", SETUP_COLS[1])):
            fr = pedal_frames(P, slug, "big")
            parts.append(dict(key=key, cx=cx, cy=SETUP_ROW, w=fr[0].width, h=fr[0].height, kind="knob", frames=fr, default=11 if key == "IN" else 21))
        fr = pedal_frames(P, slug, "big", [-60, 0, 60])
        parts.append(dict(key="QUAL", cx=SETUP_COLS[2], cy=SETUP_ROW, w=fr[0].width, h=fr[0].height, kind="pos", frames=fr, default=1))
        fr = pedal_frames(P, slug, "big", [-40, 40])
        parts.append(dict(key="CH", cx=SETUP_COLS[3], cy=SETUP_ROW, w=fr[0].width, h=fr[0].height, kind="pos", frames=fr, default=0))
    return sp.save(slug + "_setup", bg, parts)


def card(bg, box, title):
    """The notes card: a sheet taped to the board."""
    x0, y0, x1, y1 = box
    sh = Image.new("RGBA", bg.size, (0, 0, 0, 0))
    ImageDraw.Draw(sh).rectangle((x0 + 4, y0 + 8, x1 + 4, y1 + 8), fill=(0, 0, 0, 170))
    bg.alpha_composite(sh.filter(ImageFilter.GaussianBlur(8)))
    ImageDraw.Draw(bg).rectangle((x0, y0, x1, y1), fill=(234, 230, 218, 255))
    for (tx, ty, s) in ((x0 + 10, y0 - 4, 20), (x1 - 100, y0 - 4, 21), (x0 + 10, y1 - 26, 22), (x1 - 100, y1 - 26, 23)):
        t = tape(90, 30, s)
        bg.alpha_composite(t, (tx - 8, ty - 8))
    marker(bg, (x0 + x1) // 2, y0 + 30, title, 20)


# the plugin's own controls beside the pedal on its PEDAL page: (part key, label, scale, cx, cy of the knob) in two rows either side of the cable
SIDE = (("IN", "INPUT", "-12  0  +12  +24", 215, 140), ("OUT", "OUTPUT", "-24  -12  0  +12", 215, 430),
        ("QUAL", "QUALITY", "x4    x2    x1", 1065, 140), ("CH", "CHANNELS", "STEREO   MONO", 1065, 430))


def pedal_main(slug):
    """The PEDAL page with everything on it: the stored whole page (<slug>_page: the pedal, its knobs, the footswitch) and INPUT, OUTPUT, QUALITY
    and CHANNELS (the knobs of <slug>_setup) on gaffer-tape labels at its sides, over the cables' dark board. -> <slug>_main."""
    bg, parts = sp.panel(slug + "_page")
    _, setup = sp.panel(slug + "_setup")
    by = {p["key"]: p for p in setup}
    for i, (key, lab, scale, cx, cy) in enumerate(SIDE):
        t = tape(170, 40, i)
        bg.alpha_composite(t, (cx - t.width // 2, cy - 82 - t.height // 2))
        marker(bg, cx, cy - 82, lab, 20)
        t = tape(190, 30, i + 10)
        bg.alpha_composite(t, (cx - t.width // 2, cy + 74 - t.height // 2))
        marker(bg, cx, cy + 74, scale, 14)
        p = dict(by[key])
        p["cx"], p["cy"] = cx, cy
        parts.append(p)
    return sp.save(slug + "_main", bg, parts)


def pedal_notes(slug):
    """The NOTES page: the bare board and a card. -> <slug>_notes."""
    bg, _ = sp.panel(slug + "_blank")
    card(bg, (110, 50, 1170, 590), slug.upper().replace("DST1", "DST-1") + "  NOTES")
    return sp.save(slug + "_notes", bg, [])


def pedal_blank(slug):
    bg = Image.open(os.path.join(ROOT, "build", "bl_" + slug, "board", slug + "_bg.png")).convert("RGB").resize((W, H), Image.LANCZOS).convert("RGBA")
    return sp.save(slug + "_blank", bg, [])


def run(name):
    if name in PEDALS:
        return pedal_page(name), pedal_setup(name), pedal_blank(name)
    if name.endswith("+main") and name[:-5] in PEDALS:   # the one-page layout, from the stored pages (no Blender, no Analog Spice)
        return pedal_main(name[:-5]), pedal_notes(name[:-5])
    return filter_store(name, "page"), filter_store(name, "setup"), filter_store(name, "blank")


if __name__ == "__main__":
    for n in sys.argv[1:] or ["four_pole", "juno", "mono", "dst1", "ts808"]:
        print(n, run(n))
