"""BBD-104's tabs, laid out for the MPC's 1280x628 plugin area (screen pixels, y from the top of the plugin area; the walnut
bands take the top and bottom 28 px). The DELAY tab is the whole hardware panel turned on its side: DELAY (TIME, RANGE,
FEEDBACK), the level column (DRIVE, OUTPUT LEVEL, MIX), LFO (waveform, RATE, AMOUNT), and the two footswitches with their
lamps; the SPILLOVER toggle sits beside BYPASS where the MF-104Z's spillover mod put it. SYNC holds what the MF-104M does
from MIDI clock and the tap switch's hold."""
import math

from PIL import Image, ImageDraw, ImageFilter, ImageOps

import make_skin as m
from make_skin import INK, SS, Tab, font

K = m.add_knob
WHITE = (240, 240, 236)


def header(t, x0, x1, y, s):
    """A black bar with the section's name reversed out, as the MF-104M prints DELAY and LFO."""
    t.draw.rounded_rectangle((x0 * SS, (y - 15) * SS, x1 * SS, (y + 15) * SS), radius=4 * SS, fill=(20, 20, 20, 255))
    t.text((x0 + x1) / 2, y + 1, s, 19, True, WHITE)


def frame(t, x0, y0, x1, y1):
    """A section's printed outline."""
    t.draw.rounded_rectangle((x0 * SS, y0 * SS, x1 * SS, y1 * SS), radius=8 * SS, outline=(34, 34, 34, 255), width=2 * SS)


def lamp(colour, lit, d=22):
    """A jewel lamp tinted to a colour, dark when not lit."""
    im = m.asset("jewel").resize((d * SS, d * SS), Image.LANCZOS)
    a = im.getchannel("A")
    g = ImageOps.autocontrast(ImageOps.grayscale(im.convert("RGB")))
    if lit:
        c = ImageOps.colorize(g, tuple(int(v * 0.35) for v in colour), tuple(min(255, int(v * 1.15) + 40) for v in colour), mid=colour)
    else:
        c = ImageOps.colorize(g, (10, 10, 10), tuple(int(v * 0.42) for v in colour), mid=tuple(int(v * 0.22) for v in colour))
    c.putalpha(a)
    if not lit:
        return c
    out = Image.new("RGBA", ((d + 20) * SS, (d + 20) * SS), (0, 0, 0, 0))
    glow = Image.new("RGBA", out.size, (0, 0, 0, 0))
    ImageDraw.Draw(glow).ellipse((4 * SS, 4 * SS, (d + 16) * SS, (d + 16) * SS), fill=colour + (150,))
    out.alpha_composite(glow.filter(ImageFilter.GaussianBlur(5 * SS)))
    out.alpha_composite(c, (10 * SS, 10 * SS))
    return out


def footswitch_sprite(lit, colour, size=150):
    """A chrome stomp switch (the jack's nut and a domed cap) with its lamp above it."""
    s = size * SS
    im = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    cx, cy, r = s // 2, int(s * 0.62), int(s * 0.27)
    im.alpha_composite(m.shadow(im.size, (cx - r, cy - r, cx + r, cy + r), 4, 150, (0, 4)))
    nut = m.asset("jack").resize((2 * r, 2 * r), Image.LANCZOS)
    im.alpha_composite(nut, (cx - r, cy - r))
    cap = m.asset("button").resize((int(1.15 * r), int(1.15 * r)), Image.LANCZOS)
    g = ImageOps.autocontrast(ImageOps.grayscale(cap.convert("RGB")))
    chrome = ImageOps.colorize(g, (60, 62, 66), (250, 251, 253), mid=(170, 172, 176))
    chrome.putalpha(cap.getchannel("A"))
    im.alpha_composite(chrome, (cx - chrome.width // 2, cy - chrome.height // 2))
    lp = lamp(colour, lit)
    im.alpha_composite(lp, (cx - lp.width // 2, int(s * 0.16) - lp.height // 2))
    return im


def footswitch(t, key, cx, cy, name, colour_on, colour_off=None):
    """A footswitch with its lamp: an on/off pair (the lamp lit in colour_on, or colour_off when off)."""
    size = 150

    def draw(st):
        return footswitch_sprite(True if (st or colour_off) else False, colour_on if st else (colour_off or colour_on), size)

    t.text(cx, cy + size * 0.5 + 6, name, 16, True, INK)
    t.controls.append(dict(kind="pair", key=key, cx=cx, cy=cy, w=size, h=size, draw=draw))


def toggle(t, key, cx, cy, left, right, name=None, vertical=False):
    """A bat-handle mini toggle between two printed positions (left/right, or up/down)."""
    w = 40
    rot = 0 if vertical else 90
    # horizontal: the bat to the left = 0 (the up picture turned); vertical: the bat up = 1
    so, sn = (m.toggle_sprite("down", w, 0), m.toggle_sprite("up", w, 0)) if vertical else (m.toggle_sprite("up", w, rot), m.toggle_sprite("down", w, rot))
    if vertical:
        t.text(cx, cy - 52, left, 13, True, INK)
        t.text(cx, cy + 52, right, 13, True, INK)
    else:
        t.text(cx - 58, cy, left, 13, True, INK, "rm")
        t.text(cx + 58, cy, right, 13, True, INK, "lm")
    if name:
        t.text(cx, cy - (76 if vertical else 40), name, 15, True, INK)
    cw, ch = m.even(max(so.width, sn.width) / SS) + 12, m.even(max(so.height, sn.height) / SS) + 12
    # the bushing's nut, under the bat in both positions
    t.hi.alpha_composite(m.shadow(t.hi.size, ((cx - 15) * SS, (cy - 15) * SS, (cx + 15) * SS, (cy + 15) * SS), 3, 120))
    t.controls.append(dict(kind="pair", key=key, cx=cx, cy=cy, w=cw, h=ch, draw=lambda st: sn if st else so))


def wordmark(t, cx, cy):
    t.text(cx, cy - 14, "BBD-104", 40, True, INK)
    t.text(cx, cy + 22, "ANALOG  DELAY", 15, True, m.DIM)
    t.text(cx, cy + 42, "BUCKET BRIGADE  •  CIRCUIT MODEL", 11, False, m.DIM)


def delay_tab(params, out):
    t = Tab("DELAY", ["time", "feedback", "range", "drive", "output", "mix", "lfo_wave", "lfo_rate", "lfo_amount", "tap", "effect",
                      "spillover"], silver=("l", "r"))
    # DELAY: TIME, FEEDBACK, RANGE
    frame(t, 30, 40, 476, 430)
    header(t, 30, 476, 58, "DELAY")
    K(t, "time", 140, 210, 58, "mf_time", "TIME", kind="big", ring=82, bw=140, vs=17)
    K(t, "feedback", 360, 210, 50, "ten", "FEEDBACK", ring=72, bw=130, vs=17)
    toggle(t, "range", 250, 370, "SHORT", "LONG", "RANGE")
    # the level column
    frame(t, 490, 40, 780, 430)
    header(t, 490, 780, 58, "LEVEL")
    K(t, "drive", 570, 168, 38, "plain", "DRIVE", ring=56, bw=112, vs=15)
    K(t, "output", 700, 168, 38, "plain", "OUTPUT LEVEL", ring=56, bw=112, vs=15)
    K(t, "mix", 635, 330, 38, "plain", "MIX", ring=56, bw=112, vs=15)
    t.text(635 - 74, 330 + 28, "DRY", 11, True, m.DIM)
    t.text(635 + 74, 330 + 28, "WET", 11, True, m.DIM)
    # LFO: waveform, RATE, AMOUNT
    frame(t, 794, 40, 1250, 430)
    header(t, 794, 1250, 58, "LFO")
    m.add_selector(t, "lfo_wave", 880, 210, 36, ["sine", "tri", "sq", "rev", "saw", "sh", "smooth"], None)
    t.text(880, 210 + 78, "WAVE", 15, True, INK)
    K(t, "lfo_rate", 1030, 210, 46, "mf_rate", "RATE", ring=68, bw=130, vs=17)
    K(t, "lfo_amount", 1170, 210, 40, "ten", "AMOUNT", ring=60, bw=112, vs=15)
    # the footswitches, the spillover toggle, the name
    footswitch(t, "tap", 230, 498, "TAP TEMPO", (80, 230, 90))
    footswitch(t, "effect", 1000, 498, "BYPASS", (80, 230, 90), (235, 50, 40))
    toggle(t, "spillover", 1160, 498, "", "", "SPILLOVER", vertical=True)
    t.text(1160, 498 - 52, "ON", 12, True, INK)
    t.text(1160, 498 + 52, "OFF", 12, True, INK)
    wordmark(t, 620, 500)
    return t


def sync_tab(params, out):
    t = Tab("SYNC", ["time_sync", "time_div", "lfo_sync", "lfo_div", "tap_target", "out_mode"], silver=("l", "r"))
    for x0, x1, name in ((30, 420, "TIME SYNC"), (436, 826, "LFO SYNC"), (842, 1250, "TAP  &  OUTPUTS")):
        frame(t, x0, 40, x1, 380)
        header(t, x0, x1, 58, name)
    toggle(t, "time_sync", 120, 230, "", "", "SYNC", vertical=True)
    t.text(120, 230 - 52, "ON", 12, True, INK)
    t.text(120, 230 + 52, "OFF", 12, True, INK)
    K(t, "time_div", 300, 220, 46, "plain", "DIVISION", ring=66, bw=150, vs=20)
    toggle(t, "lfo_sync", 526, 230, "", "", "SYNC", vertical=True)
    t.text(526, 230 - 52, "ON", 12, True, INK)
    t.text(526, 230 + 52, "OFF", 12, True, INK)
    K(t, "lfo_div", 706, 220, 46, "plain", "DIVISION", ring=66, bw=150, vs=20)
    toggle(t, "tap_target", 960, 230, "", "", "TAP SETS", vertical=True)
    t.text(960, 230 - 52, "LFO", 12, True, INK)
    t.text(960, 230 + 52, "TIME", 12, True, INK)
    toggle(t, "out_mode", 1140, 230, "", "", "OUTPUTS", vertical=True)
    t.text(1140, 230 - 52, "SPLIT", 12, True, INK)
    t.text(1140, 230 + 52, "MIX", 12, True, INK)
    notes = ["SYNC follows the MPC's tempo: TIME to the division (within an octave of its range), the LFO to its bar position.",
             "TAP TEMPO: three taps in quarter notes set TIME (or the LFO); turning the knob gives it back.",
             "OUTPUTS: MIX = the mix on both sides; SPLIT = mix out on the left, the delay alone on the right.",
             "MIDI CC (as the MF-104M): 7 OUTPUT, 12 TIME, 13 FEEDBACK, 14 MIX, 15 RATE, 16 AMOUNT, 102 WAVE, 86 RANGE, 80 BYPASS."]
    for i, s in enumerate(notes):
        t.text(640, 432 + i * 34, s, 15, False, m.DIM)
    return t


ALL = [delay_tab, sync_tab]
