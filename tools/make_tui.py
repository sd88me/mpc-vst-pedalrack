#!/usr/bin/env python3
"""A pedal's native MPC skin (PEDAL_DIR=pedals/<slug>): skins/TUI.json + skins/Q-Links.json + the PNGs they use (the MPC plugin SDK's TUI format).
Model-72's generator (github.com/sd88me/mpc-vst-model72, tools/make_tui.py), unchanged in method:
  * skin/make_skin.py draws the art (vst/art) and vst/layout.conf; the pages are built from that at the same places
    (y = layout y - 86, knob = 2r + 10 with its value under it);
  * Q-Links in blocks of four, each block a printed-panel group with its own rectangle (QBLOCKS below);
  * a PRESETS tab: + SAVE / - DELETE a user preset, and the naming keyboard over the page while kb_open = 1 (a unit whose tabs.py sets
    PRESET_BUTTONS has those two buttons and the keyboard on its first page instead, and no PRESETS tab).
    python3 tools/make_tui.py        # draws the art first, then -> skins/   (build.sh copies it to Plugin Skins/)"""
import json, os, re, shutil, sys
from PIL import Image, ImageDraw

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ROOT = os.environ.get("PEDAL_DIR") or sys.exit("set PEDAL_DIR to a pedal's folder (pedals/<slug>); build.sh does")
ROOT = os.path.abspath(ROOT)
OUT = os.path.join(ROOT, "skins")
ART = os.path.join(ROOT, "vst", "art")
LOCK = [l.strip() for l in open(os.path.join(ROOT, "vst", "params.lock")) if l.strip()]
PARAMS = {p["key"]: p for p in json.load(open(os.path.join(ROOT, "vst", "params.json")))["params"]}
GEN = open(os.path.join(ROOT, "src", "params.h")).read()
FAV_MAX = int(re.search(r"kFavNameMax = (\d+)", GEN).group(1))
FAV_SLOTS = int(re.search(r"kFavSlots = (\d+)", GEN).group(1))
FACTORY = int(re.search(r"kFactory = (\d+)", open(os.path.join(ROOT, "src", "presets.h")).read()).group(1))
Y_OFF = 86
sys.path[:0] = [os.path.join(ROOT, "skin"), os.path.join(REPO, "common", "skin")]
import make_skin as ms   # the panel's own drawing (wood, face, URW Gothic), for the PRESETS page
import tabs as tb        # its label chips and section plates, so the notes read as labels

AMBER, INK, DIM, BOX, BOX_EDGE = (232, 134, 43), (232, 226, 208), (143, 136, 120), (14, 13, 12), (42, 40, 35)


def P(key):
    return "Parameter %d" % LOCK.index(key)


# ---- a JSON writer that keeps key order and allows the overlay widget's duplicate "version" key (Welle's) ------------------
class Obj:
    """An ordered JSON object that may repeat a key: Obj(("version", 2), ("version", 1), ...)."""
    def __init__(self, *pairs):
        self.pairs = list(pairs)


def dump(v, ind=0):
    sp = "  " * ind
    pairs = v.pairs if isinstance(v, Obj) else list(v.items()) if isinstance(v, dict) else None
    if pairs is not None:
        if not pairs:
            return "{}"
        return "{\n%s\n%s}" % (",\n".join("%s  %s: %s" % (sp, dump(k), dump(x, ind + 1)) for k, x in pairs), sp)
    if isinstance(v, list):
        if not v:
            return "[]"
        return "[\n%s\n%s]" % (",\n".join(sp + "  " + dump(x, ind + 1) for x in v), sp)
    if isinstance(v, bool):
        return "true" if v else "false"
    if isinstance(v, (int, float)):
        return repr(v)
    return json.dumps(str(v))


# ---- TUI.json building blocks (the SDK's schema, as Welle / Acid write it) --------------------------------------------
def bounds(b, focus="No", visible="Always", invalid="Show", ind=None):
    return {"version": 2, "acceptsHWFocus": focus, "showWhenDataModelInvalid": invalid, "whenVisible": visible,
            "boundsType": "Absolute", "bounds": b, "additionalInvalidatingHandles": ind or []}


def entry(name, typ, data, b, remap=None, focus="No", visible="Always", invalid="Show", ind=None):
    return {"version": 2, "componentData": {"version": 1, "name": name, "type": typ, "data": data},
            "handle remapping": {"version": 1, "map": [{"key": "Data", "value": remap}] if remap else []},
            "bounds": bounds(b, focus, visible, invalid, ind)}


def bg(colour="0"):
    side = {"version": 1, "colour": colour, "image": ""}
    return {"version": 1, "focussed": side, "unfocussed": dict(side)}


def component(children, actions=None, ignore=False, background=None):
    return {"version": 2, "actions": actions or [], "backgroundData": background or bg(), "ignoreMousePresses": ignore,
            "disableCoarseDataWheel": False, "componentsData": children}


def act(on, handler, extra="", handle="Data"):
    return {"version": 1, "onAction": on, "handler": handler, "handleName": handle, "additionalData": extra}


def text_style(h, colour, just="horizontallyCentred verticallyCentred", case="Original", style="SemiBold"):
    return {"version": 1, "font": {"version": 1, "name": "Titillium Web", "style": style, "height": float(h)}, "colour": colour,
            "justification": just, "case": case}


def value_label(b, h, colour="ffffb04a", remap=None, case="Upper Case", ind=None, just="horizontallyCentred verticallyCentred"):
    return entry("Value", "Label", {"version": 1, "textStyle": text_style(h, colour, just, case), "type": "Value", "handleName": "Data"},
                 b, remap, ind=ind)


NO_FOCUS = {"version": 1, "backgroundColour": "00000000", "outlineColour": "00000000", "backgroundInset": 2.0, "outlineThickness": 0.0}
KNOB_ACTIONS = [act("Mouse Down", "Q-Link"), act("Double Click", "Show Overlay", "knob overlay", ""), act("Enter Pressed", "Show Overlay", "knob overlay", "")]


def overlay_def():
    """The MPC's big knob overlay (double tap / Enter on a knob). The released skin lacked it; the SDK pages need it defined."""
    ov = Obj(("version", 2), ("version", 1), ("actions", [act("Focus Lost", "Focus Lost", handle="Focus Lost")]),
             ("overlayType", "Knob With Header"), ("scaleType", "Linear"), ("polarityType", "Unipolar"), ("showMinusSign", True), ("handleName", "Data"))
    return {"key": "knob overlay", "value": component([entry("overlay", "KnobOverlay", ov, "0 0 1280 800", focus="Yes")], ignore=True)}


DEFS = {}


def define(key, value):
    DEFS.setdefault(key, value)
    return key


def copy_art(name):
    shutil.copy(os.path.join(ART, os.path.basename(name)), os.path.join(OUT, os.path.basename(name)))
    return os.path.basename(name)


def save(im, name):
    im.save(os.path.join(OUT, name))
    return name


# ---- the 1.0.1 pages, from vst/layout.conf --------------------------------------------------------------------------
def parse_layout():
    tabs, order, cur = {}, [], None
    for line in open(os.path.join(ROOT, "vst", "layout.conf")):
        line = line.strip()
        m = re.match(r"\[tab (.+)\]", line)
        if m:
            cur = tabs.setdefault(m.group(1), {"items": [], "art": None})
            order.append(m.group(1))
            continue
        if not cur or not line or line.startswith("#") or line.startswith("qlinks"):
            continue
        kind, rest = line.split(None, 1)
        a = {k: v.strip('"') for k, v in re.findall(r'(\w+)=("[^"]*"|\S+)', rest)}
        if kind == "art":
            cur["art"] = a["file"]
        else:
            cur["items"].append((kind, a))
    return order, tabs


def widgets(spec, art):
    """The page's widgets at the released skin's places; pos[key] = the control's centre (for the Q-Link rectangles)."""
    kids, pos, d = [], {}, ImageDraw.Draw(art)
    for kind, a in spec["items"]:
        key = a["key"]
        g = lambda k: int(a[k])
        if kind == "knob":
            r, bw, vs = g("r"), g("bw"), g("vs")
            ks = 2 * r + 10
            strip = copy_art(a["strip"])
            name = define("knob_%s" % key, component([
                entry("Focus", "Focus", NO_FOCUS, "0 0 %d %d" % (bw, ks + 44), visible="WhenFocussed"),
                entry("Knob", "Knob", {"version": 3, "knobType": "FilmStrip", "filmStrip": strip, "numFrames": g("frames"), "invert": False,
                                       "dragOrientation": "Vertical", "handleName": "Data"}, "%d 0 %d %d" % ((bw - ks) // 2, ks, ks)),
                value_label("0 %d %d 30" % (ks + 8, bw), vs)], actions=KNOB_ACTIONS))
            x, y = g("cx") - bw // 2, g("cy") - Y_OFF - ks // 2
            kids.append(entry("", name, {"version": 1, "handleName": "Data"}, "%d %d %d %d" % (x, y, bw, ks + 44), P(key), "Yes", invalid="Hide"))
            pos[key] = (x, y, x + bw, y + ks + 44, True)
        elif kind == "toggle":
            w, h = g("w"), g("h")
            on, off = copy_art(a["img_on"]), copy_art(a["img"])
            name = define("toggle_%s" % key, component([
                entry("Focus", "Focus", NO_FOCUS, "0 0 %d %d" % (w, h), visible="WhenFocussed"),
                entry("Button", "Button", {"version": 2, "onImage": on, "offImage": off, "buttonId": 1, "numButtonsInGroup": 1, "handleName": "Data",
                                           "gestureBehaviour": "Instant"}, "0 0 %d %d" % (w, h))],
                actions=[act("Mouse Down", "Q-Link"), act("Enter Pressed", "Toggle Switch")]))
            kids.append(entry("", name, {"version": 1, "handleName": "Data"}, "%d %d %d %d" % (g("cx") - w // 2, g("cy") - Y_OFF - h // 2, w, h),
                              P(key), "Yes", invalid="Hide"))
            pos[key] = (g("cx") - w // 2, g("cy") - Y_OFF - h // 2, g("cx") + w // 2, g("cy") - Y_OFF + h // 2, False)
        elif kind == "picture":   # one image per value, shown while the value is that one
            files = a["files"].split(",")
            for i, f in enumerate(files):
                kids.append(entry(key, "Image", {"version": 2, "imageType": "Regular", "colour": "0", "image": copy_art(f)},
                                  "%d %d %d %d" % (g("x"), g("y") - Y_OFF, g("w"), g("h")), ind=["IndexedEnabling/%d/%d/%s" % (i, len(files), P(key))]))
        elif kind == "enum_h":    # transparent radio buttons over the picture
            n, sw, sh = len(a["options"].split(",")), g("sw"), g("sh")
            x0, y = g("cx") - (n * sw + (n - 1) * 2) // 2, g("cy") - Y_OFF - sh // 2
            clear = copy_art(a["img"])
            for i in range(n):
                name = define("seg_%s_%d" % (key, i), component([
                    entry("Button", "Button", {"version": 2, "onImage": clear, "offImage": clear, "buttonId": i, "numButtonsInGroup": n, "handleName": "Data",
                                               "gestureBehaviour": "Instant"}, "0 0 %d %d" % (sw, sh))], actions=[act("Mouse Down", "Q-Link")]))
                kids.append(entry("", name, {"version": 1, "handleName": "Data"}, "%d %d %d %d" % (x0 + i * (sw + 2), y, sw, sh), P(key),
                                  "Yes" if i == 0 else "No", invalid="Hide"))
            pos[key] = (x0, y, x0 + n * sw + (n - 1) * 2, y + sh, False)
        elif kind == "readout":   # a dark box painted into the page, the value in amber
            w, h = g("w"), g("h")
            x, y = g("cx") - w // 2, g("cy") - Y_OFF - h // 2
            d.rectangle((x, y, x + w - 1, y + h - 1), fill=BOX, outline=BOX_EDGE)
            kids.append(value_label("%d %d %d %d" % (x + 8, y, w - 16, h), g("tsize"), "ff" + a["tcolor"], P(key), "Original"))
        elif kind == "slider_v":
            w, h, vs = g("w"), g("h"), g("vs")
            ew, eh = (46, 34) if vs else (0, 0)   # room for the value under it (none when it shows no value)
            parts = [entry("Focus", "Focus", NO_FOCUS, "0 0 %d %d" % (w + ew, h + eh), visible="WhenFocussed"),
                     entry("Slider", "Knob", {"version": 3, "knobType": "FilmStrip", "filmStrip": copy_art(a["strip"]), "numFrames": g("frames"),
                                              "invert": False, "dragOrientation": "Vertical", "handleName": "Data"}, "%d 0 %d %d" % (ew // 2, w, h))]
            if vs:
                parts.append(value_label("0 %d %d 26" % (h + 2, w + ew), vs))
            name = define("slider_%s" % key, component(parts, actions=KNOB_ACTIONS))
            kids.append(entry("", name, {"version": 1, "handleName": "Data"}, "%d %d %d %d" % (g("cx") - (w + ew) // 2, g("cy") - Y_OFF - h // 2, w + ew, h + eh),
                              P(key), "Yes", invalid="Hide"))
            pos[key] = (g("cx") - (w + ew) // 2, g("cy") - Y_OFF - h // 2, g("cx") + (w + ew) // 2, g("cy") - Y_OFF + h // 2 + eh, bool(vs))
        elif kind == "meter":     # the STEREO field: one strip per voice dot, read only
            w, h = g("w"), g("h")
            name = define("meter_field", component([
                entry("Meter", "Knob", {"version": 3, "knobType": "FilmStrip", "filmStrip": copy_art(a["strip"]), "numFrames": g("frames"), "invert": False,
                                        "dragOrientation": "Vertical", "handleName": "Data"}, "0 0 %d %d" % (w, h))], ignore=True))
            kids.append(entry("", name, {"version": 1, "handleName": "Data"}, "%d %d %d %d" % (g("cx") - w // 2, g("cy") - Y_OFF - h // 2, w, h), P(key)))
        else:
            raise SystemExit("layout.conf: unknown widget " + kind)
    return kids, pos


# Q-Link blocks of four come from the pedal's skin/tabs.py (tb.QBLOCKS).
QBLOCKS = tb.QBLOCKS


def qrect(keys, pos, edge=None):
    """The block's rectangle: round its widgets' bounds (a knob's includes its value), with room above for the printed captions.
    `edge` moves an edge (x0 / y0 / x1 / y1) where a block would overlap its neighbour."""
    bs = [pos[k] for k in keys]
    x0, y0 = min(b[0] for b in bs) - 8, min(b[1] for b in bs) - (20 if any(b[4] for b in bs) else 8)
    x1, y1 = max(b[2] for b in bs) + 8, max(b[3] for b in bs)
    e = edge or {}
    x0, y0, x1, y1 = e.get("x0", x0), e.get("y0", y0), e.get("x1", x1), e.get("y1", y1)
    x0, y0, x1, y1 = max(x0, 2), max(y0, 30), min(x1, 1278), min(y1, 626)
    return "%d %d %d %d" % (x0, y0, x1 - x0, y1 - y0)


class Page:
    def __init__(self, name, fn, sub, kids, bgfile, blocks=(), pos=None):
        self.name, self.fn, self.sub, self.kids, self.bgfile = name, fn, sub, kids, bgfile
        blocks = [b if isinstance(b, tuple) else (b, None) for b in blocks]
        self.blocks = [list(b) for b, _ in blocks]
        self.rects = [qrect(b, pos, e) for b, e in blocks]

    def tab(self):
        kids = [entry("bg", "Image", {"version": 2, "imageType": "Regular", "colour": "0", "image": self.bgfile}, "0 0 1280 628")] + self.kids
        return {"version": 1, "tabName": self.name, "fnKeyIndex": self.fn, "fnKeySubIndex": self.sub,
                "componentDefinition": component(kids, background=bg("ff0e0d0c")), "qlinkBoundsData": self.rects}


# ---- PRESETS: save / delete a user preset, the naming keyboard -----------------------------------------------------------
def key_image(w, h, cap, lit, size=22):
    """A key in the panel's style: an amber push tab when lit, a dark one with ivory legend otherwise (URW Gothic, as the panel)."""
    S = ms.SS
    k = getattr(tb, "KEY", {})   # a unit's own look for its keys: lit, off, edge (fills), ink, ink_lit
    im = Image.new("RGBA", (w * S, h * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle((0, 0, w * S - 1, h * S - 1), 7 * S, fill=(k.get("lit", AMBER) if lit else k.get("off", (34, 32, 29))) + (255,),
                        outline=k.get("edge", (90, 84, 72)) + (255,), width=S)
    d.text((w * S // 2, h * S // 2), cap, font=ms.font(size, True), fill=k.get("ink_lit", (20, 16, 10)) if lit else k.get("ink", INK), anchor="mm")
    return im.resize((w, h), Image.LANCZOS)


def button_for(kids):
    def button(key, x, y, w, h, cap, ind=None, size=22):
        on, off = save(key_image(w, h, cap, True, size), "%s_on.png" % key), save(key_image(w, h, cap, False, size), "%s_off.png" % key)
        kids.append(entry(key, "Button", {"version": 2, "onImage": on, "offImage": off, "buttonId": 1, "numButtonsInGroup": 1, "handleName": "Data",
                                          "gestureBehaviour": "Instant"}, "%d %d %d %d" % (x, y, w, h), remap=P(key), ind=ind))
    return button


def preset_buttons(kids, spec):
    """A unit that keeps + SAVE / - DELETE on its first page (tabs.PRESET_BUTTONS = {key: (cx, cy, w, h, caption)}) instead of a PRESETS
    page: the buttons, and the naming keyboard over the page while kb_open = 1. What was on the page is hidden under the keyboard."""
    under = "IndexedEnabling/0/2/%s" % P("kb_open")
    for k in kids:
        if k["componentData"]["type"] != "Image":
            k["bounds"]["additionalInvalidatingHandles"].append(under)
    button = button_for(kids)
    for key, (cx, cy, w, h, cap) in spec.items():
        button(key, cx - w // 2, cy - h // 2, w, h, cap, [under], 18)
    keyboard(kids, button)


def presets_page(fn):
    t = ms.Tab("PRESETS", [])
    if hasattr(tb, "page_face"):   # a unit with its own look (the ones from Analog Spice): its bare plate or board
        tb.page_face(t)
    tb.nameplate(t)
    tb.plate_box(t, tb.X0, tb.X1, 78, 262, "USER PRESETS")
    tb.plate_box(t, tb.X0, tb.X1, 280, 596, "HOW IT WORKS")
    lw = 150
    rows = [("PRESET MENU", "Pick one in the PRESET menu at the top of the screen: the %d factory presets, then your own (U01 to U%02d)." % (FACTORY, FAV_SLOTS)),
            ("+ SAVE PRESET", "Names the sound as it is now and adds it to the list. A name that is already there is overwritten."),
            ("- DELETE PRESET", "Removes the user preset that is picked. The factory presets cannot be deleted."),
            ("STORED IN", "The plugin's folder (%s), shared by every project and every instance." % tb.PRESET_FILE),
            ("A PRESET HOLDS", tb.PRESET_HOLDS)]
    for i, (label, text) in enumerate(rows):
        tb.note_row(t, tb.X0 + 30, 340 + i * 48, label, text, lw)
    ms.age(t)
    art = ms.to_rgb_final(t.hi, 1280, 628)
    kids = []
    button = button_for(kids)
    under = ["IndexedEnabling/0/2/%s" % P("kb_open")]   # hidden under the keyboard, so no tap on a key reaches them
    button("fav_add", 640 - 20 - 300, 150, 300, 84, "+ SAVE PRESET", under)
    button("fav_del", 640 + 20, 150, 300, 84, "- DELETE PRESET", under)
    keyboard(kids, button)
    return Page("PRESETS", fn, 0, kids, save(art, "bg_presets.png"))


KB_ROWS = [("1234567890", ["kb_bksp"]), ("QWERTYUIOP", []), ("ASDFGHJKL-", []), ("ZXCVBNM", ["kb_space"])]


def keyboard(kids, button):
    """Profit-5's naming keyboard, in the panel's look: a full page shown while kb_open = 1 (+ SAVE PRESET opens it)."""
    ind = ["IndexedEnabling/1/2/%s" % P("kb_open")]
    t = ms.Tab("KEYBOARD", [], silver=("l", "r"))
    if hasattr(tb, "page_face"):
        tb.page_face(t)
    tb.chip(t, 80, 70, "PRESET NAME", 16, "solid", pad=14)
    ms.age(t)
    art = ms.to_rgb_final(t.hi, 1280, 628)
    d = ImageDraw.Draw(art)
    d.rectangle((250, 44, 1210, 96), fill=BOX, outline=BOX_EDGE)
    d.text((1196, 70), "MAX %d CHARACTERS" % FAV_MAX, font=ms.ImageFont.truetype(os.path.join(ms.A, "URWGothic-Book.otf"), 15), fill=DIM, anchor="rm")
    kids.append(entry("kb panel", "Image", {"version": 2, "imageType": "Regular", "colour": "0", "image": save(art, "kb_panel.png")}, "0 0 1280 628", ind=ind))
    kids.append(entry("kb name", "Label", {"version": 1, "textStyle": text_style(32, "ffff9a3c", "left verticallyCentred"), "type": "Value",
                                            "handleName": "Data"}, "266 44 760 52", remap=P("fav_name"), ind=ind))
    kw, kh, gap, x0, y0 = 98, 80, 8, 70, 116
    for r, (chars, extra) in enumerate(KB_ROWS):
        y, x = y0 + r * (kh + gap), x0 + r * 30
        for c in chars:
            button("kb_" + ("dash" if c == "-" else c.lower()), x, y, kw, kh, c, ind)
            x += kw + gap
        for k in extra:
            button(k, x, y, 1210 - x, kh, {"kb_bksp": "DEL", "kb_space": "SPACE"}[k], ind)
    y = y0 + 4 * (kh + gap)
    button("kb_shift", x0, y, 200, kh, "SHIFT", ind)
    button("kb_cancel", 640 - 130, y, 260, kh, "CANCEL", ind)
    button("kb_save", 1210 - 260, y, 260, kh, "SAVE", ind)


# ---- Q-Links.json ----------------------------------------------------------------------------------------------------
def qlinks_for(pages):
    maps = []
    for p in pages:
        q = {"Q-Link %d" % n: -1 for n in range(1, 17)}
        for gi, keys in enumerate(p.blocks[:4]):
            first = 13 - 4 * gi                        # block 1 = the top row (Q-Links 13-16), as Welle / Acid
            for i, key in enumerate(keys):
                q["Q-Link %d" % (first + i)] = LOCK.index(key)
        maps.append({"Tab": p.fn + 1, "SubTab": p.sub + 1, "Bank Direction": "RowTopDown", "Q-Links": q})
    prog = dict(maps[0]["Q-Links"])
    return {"version": 4, "info": {"version": 1, "type": "CompleteDescription"}, "Screen Mode Q-Links": {"version": 4, "map": maps},
            "Program Mode Q-Links": prog}


def browser_images():
    """Sounds mode tile and Track Edit icon with the SDK's tools/make_tile.py (MPC_SDK): the pedal's tile area of its first page
    (tabs.TILE_BOX) as the background, its name in the panel's URW Gothic Demi. Without make_tile, the plain crop (ART/tile.png).
    The MPC only shows these for instruments: for an effect they are a finished-looking folder, not something MPC OS displays."""
    import subprocess, tempfile
    out = os.path.join(OUT, "browser_images")
    sdk = os.environ.get("MPC_SDK") or os.path.expanduser("~/mpc-plugin-builder-sdk-main")
    tool = os.path.join(sdk, "tools", "make_tile.py")
    name = re.search(r'^NAME="([^"]+)"', open(os.path.join(ROOT, "pedal.sh")).read(), re.M).group(1).split()[-1]   # the model name: "CFX-108" (the name ends with it)
    page = os.path.join(ROOT, "vst", "preview", (getattr(tb, "ALL")[0].__name__.replace("_tab", "")) + ".png")
    if not os.path.isfile(tool) or not os.path.isfile(page):
        print("make_tile.py or %s not found: the plain tile instead" % page)
        shutil.copy(os.path.join(ART, "tile.png"), os.path.join(out, "soundsmode.png"))
        return
    with tempfile.TemporaryDirectory() as tmp:
        bg = os.path.join(tmp, "bg.png")
        Image.open(page).crop(getattr(tb, "TILE_BOX", (20, 30, 560, 250))).save(bg)
        subprocess.run([sys.executable, tool, "--name", name, "--background", bg,
                        "--font", os.path.join(REPO, "common", "skin", "assets", "URWGothic-Demi.otf"), "--out", out], check=True)


def main():
    if os.path.isdir(OUT):
        shutil.rmtree(OUT)
    os.makedirs(OUT)
    ms.build(os.path.join(ROOT, "vst"))   # the art and vst/layout.conf first
    order, tabs = parse_layout()
    pages, used = [], set()
    for fn, name in enumerate(order):
        spec = tabs[name]
        art = Image.open(os.path.join(ART, os.path.basename(spec["art"]))).convert("RGB")
        kids, pos = widgets(spec, art)
        if fn == 0 and getattr(tb, "PRESET_BUTTONS", None):
            preset_buttons(kids, tb.PRESET_BUTTONS)
        bgfile = save(art, "bg_%s.png" % name.replace(" ", "_").lower())
        for sub, blocks in enumerate(QBLOCKS[name]):
            for b in blocks:
                b = b[0] if isinstance(b, tuple) else b
                assert len(b) <= 4 and all(k in pos for k in b), (name, b)
                used.update(b)
            pages.append(Page(name, fn, sub, kids, bgfile, blocks, pos))
    controls = {a["key"] for s in tabs.values() for kind, a in s["items"] if kind in ("knob", "toggle", "enum_h", "slider_v")}
    missing = controls - used
    if missing:
        raise SystemExit("controls without a Q-Link: %s" % sorted(missing))
    if not getattr(tb, "PRESET_BUTTONS", None):
        pages.append(presets_page(len(order)))
    os.makedirs(os.path.join(OUT, "browser_images"))
    browser_images()
    tui = {"pageData": {"version": 1,
                        "componentDefinitions": {"version": 2, "importFiles": [],
                                                 "localComponentDefinitions": [overlay_def()] + [{"key": k, "value": v} for k, v in DEFS.items()]},
                        "replacementStrings": [], "info": {"version": 1, "type": "CompleteDescription"}, "tabs": [p.tab() for p in pages]}}
    open(os.path.join(OUT, "TUI.json"), "w").write(dump(tui) + "\n")
    json.dump(qlinks_for(pages), open(os.path.join(OUT, "Q-Links.json"), "w"), indent=1)
    print("wrote skins/: %d tabs (%s), %d files" % (len(pages), ", ".join(p.name for p in pages), len(os.listdir(OUT))))


if __name__ == "__main__":
    main()
