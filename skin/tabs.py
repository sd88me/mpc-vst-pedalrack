"""BBD-104's tabs for the MPC's 1280x628 plugin area (screen pixels, y from the top of the plugin area), after photos of
the MF-104M: a black face between oak cheeks (rendered in Blender, tools/blender/panel.py), white legends, the DELAY and
LFO sections in white outlines under white title plates, the level column between them, the lamp row and the two
footswitches below. The unit is portrait; here it is laid out landscape, in the hardware's left-to-right order, so each
section is one Q-Link block. Every control is an existing picture (CA-72's knobs, pointer knob, toggles, rockers, jewel,
jack and push button, via skin/make_skin.py): nothing is modelled again."""
from PIL import Image, ImageDraw, ImageFilter, ImageOps

import make_skin as m
from make_skin import INK, SS, Tab, font

K = m.add_knob
BLACK = (14, 14, 14)
FACE_X0, FACE_X1 = m.CHEEK, m.W - m.CHEEK


def plate_box(t, x0, x1, y0, y1, title):
    """A section: a white rounded outline whose top is a white plate with the title in black."""
    d = t.draw
    d.rounded_rectangle((x0 * SS, y0 * SS, x1 * SS, y1 * SS), radius=12 * SS, outline=INK + (255,), width=int(2.2 * SS))
    d.rounded_rectangle((x0 * SS, y0 * SS, x1 * SS, (y0 + 34) * SS), radius=12 * SS, fill=INK + (255,))
    d.rectangle((x0 * SS, (y0 + 16) * SS, x1 * SS, (y0 + 34) * SS), fill=INK + (255,))
    t.text((x0 + x1) / 2, y0 + 18, title, 22, False, BLACK)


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
    # the chrome bezel round it
    ImageDraw.Draw(out).ellipse((11 * SS, 11 * SS, (d + 13) * SS, (d + 13) * SS), outline=(110, 110, 108, 255), width=SS)
    out.alpha_composite(c, (12 * SS, 12 * SS))
    return out


def static_lamp(t, cx, cy, colour, name):
    t.put(lamp(colour, False), cx, cy)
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
    chrome.putalpha(ImageOps.invert(ImageOps.invert(mask)).filter(ImageFilter.GaussianBlur(SS)))
    im.alpha_composite(chrome, (cx - chrome.width // 2, cy - chrome.height // 2))
    return im


def footswitch(t, key, cx, cy, name, size=118):
    """The switch and its name; one picture for both states (its lamp is in the lamp row)."""
    spr = footswitch_sprite(size)
    t.text(cx - size / 2 - 14, cy, name, 18, True, INK, "rm")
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


def toggle(t, key, cx, cy, top, bottom, name):
    """A bat-handle mini toggle (CA-72's), up = 1."""
    so, sn = m.toggle_sprite("down", 40), m.toggle_sprite("up", 40)
    t.text(cx, cy - 76, name, 17, True, INK)
    t.text(cx, cy - 52, top, 13, False, INK)
    t.text(cx, cy + 52, bottom, 13, False, INK)
    cw, ch = m.even(max(so.width, sn.width) / SS) + 12, m.even(max(so.height, sn.height) / SS) + 12
    t.hi.alpha_composite(m.shadow(t.hi.size, ((cx - 15) * SS, (cy - 15) * SS, (cx + 15) * SS, (cy + 15) * SS), 3, 170))
    t.controls.append(dict(kind="pair", key=key, cx=cx, cy=cy, w=cw, h=ch, draw=lambda st: sn if st else so))


def nameplate(t):
    t.text(90, 46, "sd88me", 34, True, INK, "lm")
    italic(t, 1190, 38, "BBD-104", 26, True)
    italic(t, 1190, 62, "ANALOG DELAY", 16, True)


def delay_tab(params, out):
    t = Tab("DELAY", ["time", "range", "feedback", "drive", "output", "mix", "lfo_wave", "lfo_rate", "lfo_amount", "tap", "effect",
                      "spillover"])
    nameplate(t)
    plate_box(t, 84, 556, 82, 440, "DELAY")
    K(t, "time", 182, 268, 54, "mf_time", "TIME", kind="big", ring=76, bw=140, vs=17)
    slide(t, "range", 317, 404, "SHORT", "LONG")
    K(t, "feedback", 452, 268, 46, "ten", "FEEDBACK", ring=66, bw=124, vs=17)
    # the level column between the sections, no outline (as the hardware)
    K(t, "drive", 640, 152, 32, "none", "DRIVE", ring=50, bw=100, vs=0)
    K(t, "output", 640, 282, 32, "none", "OUTPUT\nLEVEL", ring=50, bw=100, vs=0)
    K(t, "mix", 640, 404, 32, "none", "MIX", ring=50, bw=100, vs=0)
    plate_box(t, 724, 1196, 82, 440, "LFO")
    m.add_selector(t, "lfo_wave", 812, 268, 40, ["sine", "tri", "sq", "rev", "saw", "sh", "smooth"], None)
    t.text(812, 268 + 82, "WAVE", 15, False, INK)
    K(t, "lfo_rate", 968, 268, 46, "mf_rate", "RATE", ring=66, bw=124, vs=17)
    K(t, "lfo_amount", 1118, 268, 46, "ten", "AMOUNT", ring=66, bw=124, vs=17)
    static_lamp(t, 912, 176, (240, 50, 40), "")
    t.line(912, 186, 912, 196, 2)
    t.line(912, 196, 930, 196, 2)
    # the lamp row, the footswitches, the spillover toggle
    static_lamp(t, 330, 466, (240, 50, 40), "TIME")
    static_lamp(t, 640, 466, (240, 200, 40), "LEVEL")
    bypass_lamp(t, 950, 466, "BYPASS")
    footswitch(t, "tap", 330, 556, "TAP TEMPO")
    footswitch(t, "effect", 950, 556, "BYPASS")
    toggle(t, "spillover", 1130, 548, "ON", "OFF", "SPILL")
    t.text(640, 556, "BUCKET BRIGADE ANALOG DELAY", 13, False, m.DIM)
    t.text(640, 576, "circuit model", 12, False, m.DIM)
    return t


def sync_tab(params, out):
    t = Tab("SYNC", ["time_sync", "time_div", "lfo_sync", "lfo_div", "tap_target", "out_mode"])
    nameplate(t)
    for x0, x1, name in ((84, 456, "TIME SYNC"), (468, 840, "LFO SYNC"), (852, 1196, "TAP & OUTPUTS")):
        plate_box(t, x0, x1, 82, 400, name)
    toggle(t, "time_sync", 170, 250, "ON", "OFF", "SYNC")
    K(t, "time_div", 340, 240, 46, "none", "DIVISION", ring=66, bw=150, vs=20)
    toggle(t, "lfo_sync", 554, 250, "ON", "OFF", "SYNC")
    K(t, "lfo_div", 724, 240, 46, "none", "DIVISION", ring=66, bw=150, vs=20)
    toggle(t, "tap_target", 940, 250, "LFO", "TIME", "TAP SETS")
    toggle(t, "out_mode", 1110, 250, "SPLIT", "MIX", "OUTPUTS")
    notes = ["SYNC follows the MPC's tempo: TIME to the division (within an octave of its range), the LFO to its bar position.",
             "TAP TEMPO: three taps in quarter notes set TIME (or the LFO); turning the knob gives it back.",
             "OUTPUTS: MIX = the mix on both sides; SPLIT = the mix on the left, the delay alone on the right.",
             "MIDI CC (as the MF-104M): 7 OUTPUT, 12 TIME, 13 FEEDBACK, 14 MIX, 15 RATE, 16 AMOUNT, 102 WAVE, 86 RANGE, 80 BYPASS."]
    for i, s in enumerate(notes):
        t.text(640, 444 + i * 34, s, 15, False, m.DIM)
    return t


ALL = [delay_tab, sync_tab]
