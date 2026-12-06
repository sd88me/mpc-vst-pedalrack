"""GNAW-308's PEDAL page: the 1984 "White Face" small box drawn in plan view at its measured size, from Lemus's measurements
of a real unit (assets/rat-panel.json: lemus machines/rat/docs/panel.json, panel.md says how it was measured). The plate,
cheeks and gaps, the legend box with its dividers and Helvetica-style legends (Nimbus Sans Bold stretched to each legend's
measured ink box), the three scale arcs and their seven ticks, the knobs (skirt, flat top, pointer, 300 degrees of travel),
the white block in its box and the footswitch's rings. No maker's marks: the white block carries this plugin's own name
where the logo letters are knocked out of it on the hardware."""
import json
import math
import os
import random

from PIL import Image, ImageDraw, ImageFilter, ImageFont

import make_skin as m

HERE = os.path.dirname(os.path.abspath(__file__))
P = json.load(open(os.path.join(HERE, "assets", "rat-panel.json")))
FONT = os.path.join(HERE, "assets", "NimbusSans-Bold.ttf")

SS = m.SS
MM = 5.75                                   # final pixels a millimetre: 104.4 mm tall in the 628 px page
OW, OH = P["outline"]["w"], P["outline"]["h"]
PX0 = round(m.W / 2 - OW * MM / 2)          # the outline's rear-left corner on the page
PY0 = round((m.H - OH * MM) / 2)


def hexrgb(h, a=255):
    h = h.lstrip("#")
    return (int(h[0:2], 16), int(h[2:4], 16), int(h[4:6], 16), a)


PLATE = hexrgb(P["colours"]["plate"])
CHEEK = hexrgb(P["colours"]["cheek"])
GAP = hexrgb(P["colours"]["gap"])
PRINT = (206, 207, 200, 255)                # the photo's #c5c6c0 under soft light, a little brighter for a screen
BLOCK = (206, 207, 200, 255)
KNOB_TOP = hexrgb(P["colours"]["knob_top"])
SURFACE = (30, 31, 33, 255)                 # what the pedal stands on


def px(x_mm, y_mm):
    """A plan point (mm) to final page pixels."""
    return PX0 + x_mm * MM, PY0 + y_mm * MM


def hi(x_mm, y_mm):
    a, b = px(x_mm, y_mm)
    return a * SS, b * SS


def rect_hi(x0, y0, x1, y1):
    a, b = hi(x0, y0)
    c, d = hi(x1, y1)
    return (a, b, c, d)


def noise_layer(size, amp, sigma, seed):
    rnd = random.Random(seed)
    n = Image.effect_noise(size, 64).filter(ImageFilter.GaussianBlur(sigma))
    return n.point(lambda v: max(0, min(255, 128 + int((v - 128) * amp / 32)))), rnd


def texture(im, box, amp, sigma, seed):
    """Fine crinkle-paint grain over a box of the hi-res page (lighter and darker by up to amp levels)."""
    x0, y0, x1, y1 = [int(v) for v in box]
    w, h = x1 - x0, y1 - y0
    n, _ = noise_layer((w, h), amp, sigma, seed)
    light = Image.new("RGBA", (w, h), (255, 255, 255, 0))
    light.putalpha(n.point(lambda v: max(0, v - 128) * 2))
    dark = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    dark.putalpha(n.point(lambda v: max(0, 128 - v) * 2))
    region = im.crop((x0, y0, x1, y1))
    region.alpha_composite(light)
    region.alpha_composite(dark)
    im.paste(region, (x0, y0))


def stretched_text(im, text, box_mm, fill):
    """Text stretched to its measured ink box (x0, y0, x1, y1 in mm), as Lemus fits the legends."""
    x0, y0, x1, y1 = rect_hi(*box_mm)
    w, h = int(round(x1 - x0)), int(round(y1 - y0))
    f = ImageFont.truetype(FONT, 200)
    l, t, r, b = f.getbbox(text)
    tmp = Image.new("L", (r - l, b - t), 0)
    ImageDraw.Draw(tmp).text((-l, -t), text, font=f, fill=255)
    mask = tmp.resize((w, h), Image.LANCZOS)
    im.paste(Image.new("RGBA", (w, h), fill), (int(round(x0)), int(round(y0))), mask)


def fitted_text(im, text, box_mm, fill):
    """Text at its own proportions, as large as fits the box, centred."""
    x0, y0, x1, y1 = rect_hi(*box_mm)
    f = ImageFont.truetype(FONT, 200)
    l, t, r, b = f.getbbox(text)
    k = min((x1 - x0) / (r - l), (y1 - y0) / (b - t))
    w, h = int((r - l) * k), int((b - t) * k)
    tmp = Image.new("L", (r - l, b - t), 0)
    ImageDraw.Draw(tmp).text((-l, -t), text, font=f, fill=255)
    mask = tmp.resize((w, h), Image.LANCZOS)
    im.paste(Image.new("RGBA", (w, h), fill), (int((x0 + x1 - w) / 2), int((y0 + y1 - h) / 2)), mask)


def draw_page(t, pedal=True):
    """The whole PEDAL page into the tab's hi-res picture: the surface, the pedal's shadow, the pedal (pedal=False: the surface
    alone, the other pages' face)."""
    W, H = m.W * SS, m.H * SS
    im = Image.new("RGBA", (W, H), SURFACE)
    texture(im, (0, 0, W, H), 5, 1.2, 3)
    # a soft pool of light on the surface, darker towards the edges
    vig = Image.new("L", (W, H), 0)
    ImageDraw.Draw(vig).ellipse((-W * 0.1, -H * 0.4, W * 1.1, H * 1.4), fill=255)
    vig = vig.filter(ImageFilter.GaussianBlur(120 * SS))
    shade = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    shade.putalpha(vig.point(lambda v: int((255 - v) * 0.55)))
    im.alpha_composite(shade)
    if not pedal:
        t.hi = im
        t.no_age = True
        return
    # the pedal's shadow
    sh = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    ImageDraw.Draw(sh).rounded_rectangle(rect_hi(-0.5, 1.5, OW + 0.5, OH + 2.5), radius=4 * MM * SS, fill=(0, 0, 0, 200))
    im.alpha_composite(sh.filter(ImageFilter.GaussianBlur(9 * SS)))
    d = ImageDraw.Draw(im)
    # the outline: gaps, then the cheeks (their ends round over), then the top plate
    d.rounded_rectangle(rect_hi(0, 0, OW, OH), radius=3 * MM * SS, fill=GAP)
    ch = P["cheeks"]
    for side in ("left", "right"):
        box = rect_hi(ch[side]["x0"], 0, ch[side]["x1"], OH)
        d.rounded_rectangle(box, radius=1.0 * MM * SS, fill=CHEEK)
        texture(im, box, 6, 0.8, 5 if side == "left" else 6)
        # the light from above catches the cheek's rounded top edge
        x0, y0, x1, y1 = box
        d.line([(x0 + 0.35 * MM * SS, y0 + 2 * MM * SS), (x0 + 0.35 * MM * SS, y1 - 2 * MM * SS)], fill=(58, 58, 60, 255), width=SS)
    st = P["shell_top"]
    plate = rect_hi(st["x0"], st["y0"], st["x1"], st["y1"])
    d.rectangle(plate, fill=PLATE)
    texture(im, plate, 9, 0.7, 7)
    # the plate's rear and front bends: a highlight at the rear, a falling-off at the front
    x0, y0, x1, y1 = plate
    bend = Image.new("RGBA", (W, H), (0, 0, 0, 0))   # (drawn on its own layer: ImageDraw replaces, it doesn't blend)
    bd = ImageDraw.Draw(bend)
    for k in range(int(1.2 * MM * SS)):
        a = int(34 * (1 - k / (1.2 * MM * SS)) ** 2)
        bd.line([(x0, y0 + k), (x1, y0 + k)], fill=(255, 255, 255, a))
        bd.line([(x0, y1 - k), (x1, y1 - k)], fill=(0, 0, 0, a * 3))
    im.alpha_composite(bend)
    d = ImageDraw.Draw(im)

    # the legend box and its dividers
    lb = P["legend_box"]
    sw = max(1, round(lb["stroke"] * MM * SS))
    d.rectangle(rect_hi(lb["x0"], lb["y0"], lb["x1"], lb["y1"]), outline=PRINT, width=sw)
    for xd in lb["divs"]:
        a, b = hi(xd, lb["y0"])
        _, c = hi(xd, lb["y1"])
        d.line([(a, b), (a, c)], fill=PRINT, width=sw)
    for lab in P["labels"]:
        stretched_text(im, lab["text"], (lab["x0"], lab["y0"], lab["x1"], lab["y1"]), PRINT)

    # the scales: an arc from -135 to +135 degrees and seven ticks running in under the knob
    for sc in P["scales"]:
        cx, cy = hi(sc["cx"], sc["cy"])
        r = sc["r"] * MM * SS
        w = max(1, round(sc["stroke"] * MM * SS))
        d.arc((cx - r, cy - r, cx + r, cy + r), start=-135 - 90, end=135 - 90, fill=PRINT, width=w)
        rin = P["tick_r_in"] * MM * SS
        tw = max(1, round(P["tick_w"] * MM * SS))
        for deg in sc["tick_deg"]:
            a = math.radians(deg)
            d.line([(cx + rin * math.sin(a), cy - rin * math.cos(a)), (cx + (r + w / 2) * math.sin(a), cy - (r + w / 2) * math.cos(a))],
                   fill=PRINT, width=tw)

    # the white block in its box, this plugin's name knocked out of it
    rb, wb = P["rat_box"], P["white_block"]
    d.rectangle(rect_hi(rb["x0"], rb["y0"], rb["x1"], rb["y1"]), outline=PRINT, width=max(1, round(rb["stroke"] * MM * SS)))
    d.rectangle(rect_hi(wb["x0"], wb["y0"], wb["x1"], wb["y1"]), fill=BLOCK)
    pl = P["places"]
    # left to right across the letters' places: RODENT, then 308 smaller
    fitted_text(im, "GNAW", (pl["proco"]["x0"], pl["rat"]["y0"] + 1.0, 61.0, pl["rat"]["y1"] - 1.0), PLATE)
    fitted_text(im, "308", (63.0, pl["rat"]["y0"] + 3.0, pl["rat"]["x1"], pl["rat"]["y1"] - 3.0), PLATE)
    t.hi = im
    t.no_age = True


def knob_centre(name):
    sc = next(s for s in P["scales"] if s["name"] == name)
    return px(sc["cx"], sc["cy"])


KN = P["knobs"]


def knob(side, deg):
    """One frame of a knob seen from above (hi-res, side x side): its shadow, the fluted skirt, the flat top lit from
    above, the white pointer at deg (degrees from 12 o'clock, clockwise)."""
    im = Image.new("RGBA", (side, side), (0, 0, 0, 0))
    c = side / 2
    rs = KN["skirt_d"] / 2 * MM * SS
    rt = KN["top_d"] / 2 * MM * SS
    sh = Image.new("RGBA", (side, side), (0, 0, 0, 0))
    ImageDraw.Draw(sh).ellipse((c - rs, c - rs + 2.2 * SS, c + rs, c + rs + 2.2 * SS), fill=(0, 0, 0, 210))
    im.alpha_composite(sh.filter(ImageFilter.GaussianBlur(3 * SS)))
    d = ImageDraw.Draw(im)
    d.ellipse((c - rs, c - rs, c + rs, c + rs), fill=(16, 16, 16, 255))
    # the skirt's flutes, just showing round the top
    for k in range(48):
        a = 2 * math.pi * k / 48
        lit = 0.5 + 0.5 * -math.cos(a)          # lighter at the rear (the light is above and behind)
        g = int(14 + 26 * lit)
        d.line([(c + rt * 0.985 * math.sin(a), c - rt * 0.985 * math.cos(a)), (c + rs * math.sin(a), c - rs * math.cos(a))],
               fill=(g, g, g, 255), width=max(1, SS))
    # the flat top: a soft gradient, a little lighter towards the rear, and a fine bevel
    top = Image.new("RGBA", (side, side), (0, 0, 0, 0))
    td = ImageDraw.Draw(top)
    steps = 24
    for k in range(steps):
        rr = rt * (1 - k / steps)
        off = -0.06 * rt * (k / steps)
        v = KNOB_TOP[0] + int(10 * k / steps)
        td.ellipse((c - rr, c - rr + off, c + rr, c + rr + off), fill=(v, v, v, 255))
    mask = Image.new("L", (side, side), 0)
    ImageDraw.Draw(mask).ellipse((c - rt, c - rt, c + rt, c + rt), fill=255)
    im.paste(top, (0, 0), mask)
    d = ImageDraw.Draw(im)
    d.arc((c - rt, c - rt, c + rt, c + rt), start=200, end=340, fill=(70, 70, 70, 255), width=SS)
    d.arc((c - rt, c - rt, c + rt, c + rt), start=20, end=160, fill=(8, 8, 8, 255), width=SS)
    # the pointer
    a = math.radians(deg)
    r0, r1 = KN["pointer_r0"] * MM * SS, KN["pointer_r1"] * MM * SS
    d.line([(c + r0 * math.sin(a), c - r0 * math.cos(a)), (c + r1 * math.sin(a), c - r1 * math.cos(a))],
           fill=(232, 232, 226, 255), width=max(2, round(KN["pointer_w"] * MM * SS)))
    return im


FS = P["footswitch"]


def footswitch_centre():
    return px(FS["x"], FS["y"])


def footswitch_side():
    return int(math.ceil(FS["bezel_d"] * MM)) + 16


def footswitch(side_final):
    """The footswitch from above (hi-res): the knurled nut, its face, the dark groove, the bushing's chrome ring, the
    plunger, as Lemus measured the rings."""
    side = side_final * SS
    im = Image.new("RGBA", (side, side), (0, 0, 0, 0))
    c = side / 2
    R = lambda dmm: dmm / 2 * MM * SS  # noqa: E731
    sh = Image.new("RGBA", (side, side), (0, 0, 0, 0))
    ImageDraw.Draw(sh).ellipse((c - R(FS["bezel_d"]), c - R(FS["bezel_d"]) + 2 * SS, c + R(FS["bezel_d"]), c + R(FS["bezel_d"]) + 2 * SS), fill=(0, 0, 0, 200))
    im.alpha_composite(sh.filter(ImageFilter.GaussianBlur(3 * SS)))

    def chrome_disc(r, lo, hi_, seed):
        disc = Image.new("RGBA", (side, side), (0, 0, 0, 0))
        dd = ImageDraw.Draw(disc)
        n = 36
        for k in range(n):   # light from above and behind: a vertical gradient across the disc
            y0 = c - r + 2 * r * k / n
            v = hi_ - (hi_ - lo) * (k / (n - 1)) ** 0.8
            dd.rectangle((c - r, y0, c + r, y0 + 2 * r / n + 1), fill=(int(v), int(v * 0.97), int(v * 0.94), 255))
        mk = Image.new("L", (side, side), 0)
        ImageDraw.Draw(mk).ellipse((c - r, c - r, c + r, c + r), fill=255)
        im.paste(disc, (0, 0), mk)

    # the knurled edge: 60 teeth
    chrome_disc(R(FS["bezel_d"]), 70, 210, 1)
    d = ImageDraw.Draw(im)
    for k in range(60):
        a = 2 * math.pi * k / 60
        d.line([(c + R(FS["knurl_d"]) * math.sin(a), c - R(FS["knurl_d"]) * math.cos(a)),
                (c + R(FS["bezel_d"]) * math.sin(a), c - R(FS["bezel_d"]) * math.cos(a))], fill=(40, 40, 42, 255), width=SS)
    chrome_disc(R(FS["knurl_d"]), 95, 225, 2)           # the nut's face
    d = ImageDraw.Draw(im)
    r = R(FS["groove_d"])
    d.ellipse((c - r, c - r, c + r, c + r), fill=(28, 26, 26, 255))   # the groove
    chrome_disc(R(FS["bushing_d"]), 110, 240, 3)        # the bushing's ring
    chrome_disc(R(FS["plunger_d"]), 70, 175, 4)         # the plunger, duller (worn)
    d = ImageDraw.Draw(im)
    r = R(FS["plunger_d"])
    d.arc((c - r, c - r, c + r, c + r), start=200, end=340, fill=(235, 235, 235, 255), width=SS)
    return im


TILE_BOX = (int(PX0), int(PY0 + 4 * MM), int(PX0 + OW * MM), int(PY0 + 4 * MM + OW * MM * 110 / 270))
