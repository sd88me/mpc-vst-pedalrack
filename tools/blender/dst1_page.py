"""DST-1's whole page (Pedal Rack; from Analog Spice's tools/blender/distortion.py, which showed the top 57 % in a 350 px panel): the whole pedal
on the pedalboard, 1280 x 628 (run with PH=628), scaled by S = 0.62 so the footswitch pad and the foot of the body fit.
The Distortion panel: the compact pedal itself, as it sits on a pedalboard (after the user's photo of the original, 513 x 913 px: positions below are
photo px scaled by S = 0.6 about the pedal's centre line; the panel shows its top 57 %: controls, LED, legends and the top edge of the footswitch pad).
Orange die-cast body with the step to the switch plate, TONE / DIST knobs (black ribbed skirt, silver cap) and the smaller LEVEL knob, CHECK LED,
OUTPUT / INPUT legends with arrows, side jacks with patch cables running off the board. Print: "Distortion" and the model number DS-1; no maker's name.
   bg / full / parts: knob (big, 33 frames), knobs (small, 33 frames).   Positions shared with skin/pages.py distortion_panel through LAYOUT."""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from lib import *

S = 0.62                      # page px per photo px
def PX(px): return 640 + S * (px - 257)      # photo x -> panel x (the pedal's centre line, photo x 257, on the panel's centre)
def PY(py): return 31 + S * py               # photo y -> panel y

M_ORANGE = worn_paint((0.66, 0.16, 0.010), "orange", rough=0.40, wear=0.22)
M_PRINT = mat("print", (0.015, 0.015, 0.015), 0.55)
M_RUBBER = mat("rubber", (0.035, 0.035, 0.037), 0.85, spec=0.2, noise_bump=0.2)
M_SKIRT = mat("skirt", (0.012, 0.012, 0.013), 0.38, spec=0.5, coat=0.2)
M_ALU = mat("alu", (0.82, 0.82, 0.81), 0.34, metal=1.0, spec=0.5, noise_bump=0.15)
M_CARPET = mat("carpet", (0.020, 0.020, 0.022), 0.95, spec=0.1, noise_bump=1.0, noise_col=0.25)
M_CABLE = mat("cable", (0.010, 0.010, 0.011), 0.5, spec=0.3, coat=0.2)
M_LEDR = mat("ledr", (0.30, 0.012, 0.01), 0.2, spec=0.7)

LAYOUT = {"tone": (PX(140), PY(110), S * 66), "dist": (PX(375), PY(110), S * 66), "level": (PX(258), PY(200), S * 50), "led": (PX(258), PY(52))}
BODY_X0, BODY_X1, STEP_Y, BOT_Y = PX(14), PX(500), PY(292), PY(905)
ANG = (-144, 144)             # the printed min / max dots


def ribbed(name, R, h, ribs, depth, m, parent=None, z0=0.0):
    n = ribs * 6; bm = bmesh.new(); bot, top = [], []
    for i in range(n):
        t = 2 * math.pi * i / n; f = 1.0 - depth * (0.5 + 0.5 * math.cos(ribs * t))
        bot.append(bm.verts.new((R * f * math.sin(t), R * f * math.cos(t), z0))); top.append(bm.verts.new((R * f * math.sin(t), R * f * math.cos(t), z0 + h)))
    bm.faces.new(list(reversed(bot))); bm.faces.new(top)
    for i in range(n):
        j = (i + 1) % n; bm.faces.new((bot[i], bot[j], top[j], top[i]))
    o = mesh_obj(name, bm, m, parent); smooth(o, 30); return o


def pedal_knob(name, r_px):
    """A Moog-style knob (user, 2026-11-26): black, a low flared skirt with fine knurling, a knurled body, a flat top with a brushed aluminium insert
    and a black pointer line from its centre to the edge (12 o'clock at 0)."""
    R = r_px / 100.0
    sk = ribbed(name, R, R * 0.16, 72, 0.025, M_SKIRT); bevel(sk, R * 0.05, 3)                         # the flared skirt
    bd = ribbed(name + "b", R * 0.80, R * 0.60, 40, 0.05, M_SKIRT, sk, R * 0.14); bevel(bd, R * 0.04, 3)  # the knurled body
    ins = cylinder(name + "i", R * 0.64, R * 0.04, R * 0.725, M_ALU, 96, None, sk); smooth(ins); bevel(ins, R * 0.01, 2)
    box(name + "l", R * 0.07, R * 0.58, 0.004, (0, R * 0.33, R * 0.767), M_PRINT, sk)                    # the pointer, centre to edge
    box(name + "w", R * 0.06, R * 0.16, 0.004, (0, R * 0.90, R * 0.162), M_WHITE, sk)                    # a white index on the skirt
    return sk


def arrow(x, y, w, left=True):
    """A printed arrow pointing left: a shaft and a head."""
    box("ash", w / 100.0, 0.026, 0.0008, (X(x), Y(y), 0.5502), M_PRINT)
    bm = bmesh.new(); hx = X(x - w / 2) if left else X(x + w / 2); s = 1 if left else -1    # hx: the tip end; the head's base lies inwards
    v = [bm.verts.new((hx + s * 0.11, Y(y) + 0.065, 0.5503)), bm.verts.new((hx + s * 0.11, Y(y) - 0.065, 0.5503)), bm.verts.new((hx - s * 0.02, Y(y), 0.5503))]
    bm.faces.new(v); mesh_obj("ahd", bm, M_PRINT)


def build(with_parts=True):
    # the pedalboard: dark hook-and-loop carpet over the whole panel
    box("board", PW / 100.0 + 0.4, PH / 100.0 + 0.4, 0.10, (0, 0, -0.05), M_CARPET)
    if os.environ.get("BOARD_ONLY") == "1": return   # the bare board (the SETUP page's background)
    # patch cables into the side jacks (jack centre: photo y 345), off the board to both sides
    jy = PY(345)
    for side in (-1, 1):
        x0 = BODY_X0 if side < 0 else BODY_X1
        nut = cylinder("nut", 0.13, 0.08, 0, M_NICKEL, 6); nut.rotation_euler = (0, math.radians(90), 0); nut.location = (X(x0) + side * 0.04, Y(jy), 0.26)
        plug = cylinder("plug", 0.11, 0.55, 0, M_CHROME, 48); plug.rotation_euler = (0, math.radians(90), 0); plug.location = (X(x0) + side * 0.08 + (0 if side > 0 else -0.55), Y(jy), 0.26)
        bm = bmesh.new(); bmesh.ops.create_cone(bm, cap_ends=True, segments=32, radius1=0.075, radius2=0.075, depth=6.0); cab = mesh_obj("cable", bm, M_CABLE)
        cab.rotation_euler = (0, math.radians(90), 0); cab.location = (X(x0) + side * (0.63 + 3.0), Y(jy), 0.20); smooth(cab)
    # the body: the control section and the raised switch plate (a small step and a groove at the hinge line)
    w = (BODY_X1 - BODY_X0) / 100.0; cx = X((BODY_X0 + BODY_X1) / 2)
    top = box("top", w, (STEP_Y - PY(0)) / 100.0 + 0.06, 0.55, (cx, Y((PY(0) + STEP_Y) / 2) + 0.03, 0.275), M_ORANGE); bevel(top, 0.10, 6)
    plate = box("plate", w, (BOT_Y - STEP_Y - 4) / 100.0, 0.60, (cx, Y((STEP_Y + 4 + BOT_Y) / 2), 0.30), M_ORANGE); bevel(plate, 0.09, 6)
    # the footswitch pad (its top edge shows at the bottom of the panel)
    pad = box("pad", S * 430 / 100.0, S * 300 / 100.0, 0.08, (cx, Y(PY(545) + S * 150), 0.63), M_RUBBER); bevel(pad, 0.04, 4)
    F = FONT_SANS; z = 0.5502
    def t(s, x, y, size, track=0.06): o = text(s, x, y, size, M_PRINT, track, F); o.location.z = z; return o
    t("CHECK", PX(258), PY(22), S * 26, 0.04)
    for key, lab, ly in (("tone", "TONE", 228), ("level", "LEVEL", 128), ("dist", "DIST", 228)):
        x, y, r = LAYOUT[key]; t(lab, x, PY(ly), S * 34, 0.04)
        if key != "level":
            for a in ANG: d = dot(x + 1.45 * r * math.sin(math.radians(a)), y - 1.45 * r * math.cos(math.radians(a)), 3.2, M_PRINT); d.location.z = z
    o = t("OUTPUT", PX(150), PY(340), S * 34, 0.04); o.location.z = 0.6002; arrow(PX(56), PY(340), S * 46, True)
    o = t("INPUT", PX(392), PY(340), S * 34, 0.04); o.location.z = 0.6002; arrow(PX(468), PY(340), S * 46, True)
    for ob in bpy.data.objects:
        if ob.name.startswith(("ash", "ahd")): ob.location.z += 0.05
    o = t("Distortion", PX(258), PY(462), S * 74, 0.0); o.location.z = 0.6002
    o = t("DS-1", PX(258), PY(516), S * 38, 0.08); o.location.z = 0.6002
    lx, ly = LAYOUT["led"]; j = jewel(lx, ly, 0.12, M_LEDR)
    for ob in bpy.data.objects:
        if ob.name.startswith(("bezel", "lens")): ob.location.z += 0.55
    if with_parts:
        for key in ("tone", "dist", "level"):
            x, y, r = LAYOUT[key]; k = pedal_knob(key, r); k.location = (X(x), Y(y), 0.55); turn(k, 0)


JOBS = [("knob", lambda: pedal_knob("k", LAYOUT["tone"][2]), 114, knob_angles(*ANG), turn),
        ("knobs", lambda: pedal_knob("ks", LAYOUT["level"][2]), 88, knob_angles(*ANG), turn)]


def look():
    pl = bpy.data.objects.new("pl", bpy.data.meshes.new("pl")); bm = bmesh.new(); bmesh.ops.create_grid(bm, x_segments=1, y_segments=1, size=4); bm.to_mesh(pl.data); bm.free(); link(pl, M_ORANGE)
    pedal_knob("k", 50); return 0.0, 2.0


run("dst1", build, JOBS, look, M_ORANGE)
