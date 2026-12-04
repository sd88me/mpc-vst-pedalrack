"""A filter panel's plate from the spec skin/pages.py exports (plugin-chain/skin/rendered/<name>/spec.json: the plate's paint and rack slots,
the printed legends and lines, the screws), rendered with lib.py. The filters keep their own knobs, faders and switches (drawn over it).
   ... blender -b -P tools/blender/flat.py -- OUTDIR bg SAMPLES SPEC.json NAME"""
import json, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from lib import *

spec = json.load(open(argv[3])); NAME = argv[4] if len(argv) > 4 else "flat"
_mats = {}
SLOTS = []


def lin(c):   # sRGB 0..1 or 0..255 -> linear
    c = [v / 255.0 if max(c) > 1.0 else v for v in c]
    return tuple(v ** 2.2 for v in c)


def ink(col):
    k = tuple(col)
    if k not in _mats: _mats[k] = mat("ink%d" % len(_mats), lin(col), 0.6)
    return _mats[k]


def build(with_parts=False):
    for e in spec:
        t = e["t"]
        if t == "plate":
            paint = worn_paint(lin(e["paint"] or (0.1, 0.1, 0.11)), "plate", rough=0.5, wear=0.35)
            sl = e["slots"]; w = sl[0][2] / 100.0 if sl else 0.3; h = sl[0][3] / 100.0 if sl else 0.15
            panel(paint, slots=[(x, y) for (x, y, _, _) in sl], slot_size=(w, h))
            for (x, y, _, sh) in sl: rack_screw(x, y, sh)
            SLOTS[:] = [(x, y) for (x, y, _, _) in sl]
        elif t == "text":
            font = FONT_SANS if e["font"] == "sans" else FONT
            al = {"mm": "CENTER", "lm": "LEFT", "rm": "RIGHT"}.get(e["anchor"], "CENTER")
            text(e["s"], e["x"], e["y"], e["size"], ink(e["col"]), e["track"], font, al)
        elif t == "line":
            line(e["x0"], e["y0"], e["x1"], e["y1"], e["w"], ink(e["col"]))
        elif t == "screw":
            if any(abs(e["x"] - x) < 6 and abs(e["y"] - y) < 6 for (x, y) in SLOTS): continue   # the slot's rack screw is already there
            screw(e["x"], e["y"], e["r"], kind=e["kind"])


run(NAME, build, [])
