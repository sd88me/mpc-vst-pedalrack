"""TS808's whole page (Pedal Rack; from Analog Spice's tools/blender/overdrive.py, which showed the control section in a 350 px panel): the whole
pedal on the pedalboard, 1280 x 628 (run with PH=628), scaled by S = 0.8, the treadle with its white border closed at the foot of the body.
The Overdrive panel: the compact pedal itself, as it sits on a pedalboard (after the Wikimedia Commons photo of a 1979-era unit, File:Ibanez TS808 Tube
Screamer (48588080527).jpg, CC BY; kept in private/ as reference only: positions below are photo px scaled by S = 0.9 about the pedal's centre line; the panel
shows the control section, the step and the top of the front face). Mint-green enamel body with the step to the switch plate, three black knurled knobs with a
short white pointer near the rim and a dotted arc printed round each (OVERDRIVE top left, LEVEL top right, TONE below between them), the red LED, the white
border lines, side jacks with patch cables running off the board. Print: control names and the model number TS808; no maker's name or logo.
   bg / full / parts: knob (33 frames, 120 px).   Positions shared with skin/pages.py overdrive_panel through LAYOUT."""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from lib import *

S = 0.8
def PX(px): return 640 + S * (px - 432)      # photo x -> panel x (the pedal's centre line, photo x 432, on the panel's centre)
def PY(py): return 30 + S * (py - 412)      # photo y -> panel y

M_GREEN = worn_paint((0.050, 0.46, 0.19), "green", rough=0.38, wear=0.12)
M_PRINT = mat("print", (0.80, 0.86, 0.80), 0.45)
M_RUBBER = mat("rubber", (0.035, 0.035, 0.037), 0.85, spec=0.2, noise_bump=0.2)
M_SKIRT = mat("skirt", (0.012, 0.012, 0.013), 0.38, spec=0.5, coat=0.2)
M_TOP = mat("top", (0.008, 0.008, 0.009), 0.18, spec=0.6, coat=0.8)
M_CARPET = mat("carpet", (0.020, 0.020, 0.022), 0.95, spec=0.1, noise_bump=1.0, noise_col=0.25)
M_CABLE = mat("cable", (0.010, 0.010, 0.011), 0.5, spec=0.3, coat=0.2)
M_LEDR = mat("ledr", (0.55, 0.03, 0.04), 0.2, spec=0.7, emit=(0.9, 0.05, 0.08), emit_s=0.6)

LAYOUT = {"overdrive": (PX(310), PY(515), S * 56), "level": (PX(540), PY(505), S * 56), "tone": (PX(428), PY(605), S * 56), "led": (PX(430), PY(448))}
BODY_X0, BODY_X1, STEP_Y, BOT_Y = PX(222), PX(642), PY(690), PY(1122)
TOP_X0, TOP_X1 = PX(234), PX(620)
ANG = (-135, 135)


def ribbed(name, R, h, ribs, depth, m, parent=None, z0=0.0, r_top=None):
    r_top = r_top or R; n = ribs * 4; bm = bmesh.new(); bot, top = [], []
    for i in range(n):
        t = 2 * math.pi * i / n; f = 1.0 - depth * (0.5 + 0.5 * math.cos(ribs * t))
        bot.append(bm.verts.new((R * f * math.sin(t), R * f * math.cos(t), z0))); top.append(bm.verts.new((r_top * f * math.sin(t), r_top * f * math.cos(t), z0 + h)))
    bm.faces.new(list(reversed(bot))); bm.faces.new(top)
    for i in range(n):
        j = (i + 1) % n; bm.faces.new((bot[i], bot[j], top[j], top[i]))
    o = mesh_obj(name, bm, m, parent); smooth(o, 30); return o


def pedal_knob(name, r_px):
    """The pedal's knob (photo): black, a finely knurled cylinder that tapers a little toward a flat glossy top, a short white pointer line near the rim
    (12 o'clock at 0)."""
    R = r_px / 100.0
    bd = ribbed(name, R, R * 0.78, 50, 0.045, M_SKIRT, None, 0.0, R * 0.90); bevel(bd, R * 0.04, 3)
    tp = cylinder(name + "t", R * 0.86, R * 0.06, R * 0.76, M_TOP, 96, R * 0.80, bd); smooth(tp); bevel(tp, R * 0.03, 3)
    box(name + "l", R * 0.075, R * 0.34, 0.004, (0, R * 0.68, R * 0.823), M_WHITE, bd)
    return bd


def _unused_arrow(x, y, w, left=True):
    """A printed arrow pointing left: a shaft and a head."""
    box("ash", w / 100.0, 0.026, 0.0008, (X(x), Y(y), 0.5502), M_PRINT)
    bm = bmesh.new(); hx = X(x - w / 2) if left else X(x + w / 2); s = 1 if left else -1    # hx: the tip end; the head's base lies inwards
    v = [bm.verts.new((hx + s * 0.11, Y(y) + 0.065, 0.5503)), bm.verts.new((hx + s * 0.11, Y(y) - 0.065, 0.5503)), bm.verts.new((hx - s * 0.02, Y(y), 0.5503))]
    bm.faces.new(v); mesh_obj("ahd", bm, M_PRINT)


def build(with_parts=True):
    # the pedalboard: dark hook-and-loop carpet over the whole panel
    box("board", PW / 100.0 + 0.4, PH / 100.0 + 0.4, 0.10, (0, 0, -0.05), M_CARPET)
    if os.environ.get("BOARD_ONLY") == "1": return   # the bare board (the SETUP page's background)
    jy = PY(722)
    for side in (-1, 1):
        x0 = BODY_X0 if side < 0 else BODY_X1
        nut = cylinder("nut", 0.13, 0.08, 0, M_NICKEL, 6); nut.rotation_euler = (0, math.radians(90), 0); nut.location = (X(x0) + side * 0.04, Y(jy), 0.26)
        plug = cylinder("plug", 0.11, 0.55, 0, M_CHROME, 48); plug.rotation_euler = (0, math.radians(90), 0); plug.location = (X(x0) + side * 0.08 + (0 if side > 0 else -0.55), Y(jy), 0.26); smooth(plug)
        bm = bmesh.new(); bmesh.ops.create_cone(bm, cap_ends=True, segments=32, radius1=0.075, radius2=0.075, depth=6.0); cab = mesh_obj("cable", bm, M_CABLE)
        cab.rotation_euler = (0, math.radians(90), 0); cab.location = (X(x0) + side * (0.63 + 3.0), Y(jy), 0.20); smooth(cab)
    # the body: the narrower control section on top, the wider lower body below the step
    cxm = X((TOP_X0 + TOP_X1) / 2)
    top = box("top", (TOP_X1 - TOP_X0) / 100.0, (STEP_Y - PY(412)) / 100.0 + 0.06, 0.55, (cxm, Y((PY(412) + STEP_Y) / 2) + 0.03, 0.275), M_GREEN); bevel(top, 0.10, 6)
    low = box("low", (BODY_X1 - BODY_X0) / 100.0, (BOT_Y - STEP_Y - 4) / 100.0, 0.58, (X((BODY_X0 + BODY_X1) / 2), Y((STEP_Y + 4 + BOT_Y) / 2), 0.29), M_GREEN); bevel(low, 0.09, 6)
    F = FONT_SANS; z = 0.5502
    def t(s, x, y, size, track=0.04, zz=None): o = text(s, x, y, size, M_PRINT, track, F); o.location.z = zz or z; return o
    for key, lab, ly in (("overdrive", "OVERDRIVE", 575), ("level", "LEVEL", 580), ("tone", "TONE", 522)):
        x, y, r = LAYOUT[key]; t(lab, x, PY(ly), S * 21, 0.02)
        for k in range(11):
            a = math.radians(ANG[0] + (ANG[1] - ANG[0]) * k / 10.0); d = dot(x + 1.24 * r * math.sin(a), y - 1.24 * r * math.cos(a), 2.0, M_PRINT); d.location.z = z
    # the white border (photo): a rectangle's top edge with rounded corners, running down both sides of the front face
    zb = 0.5802
    def ln(x0, y0, x1, y1): o = line(x0, y0, x1, y1, 2.2, M_PRINT, zb); o.location.z = zb
    bx0, bx1, by = PX(250), PX(606), PY(712)
    bb = PY(1092)
    ln(bx0 + 14, by, bx1 - 14, by); ln(bx0, by + 14, bx0, bb - 14); ln(bx1, by + 14, bx1, bb - 14); ln(bx0 + 14, bb, bx1 - 14, bb)
    for (x0, y0, sx, sy) in ((bx0, by, 1, 1), (bx1, by, -1, 1), (bx0, bb, 1, -1), (bx1, bb, -1, -1)):   # the rounded corners
        for k in range(6):
            a0, a1 = math.radians(90 * k / 6), math.radians(90 * (k + 1) / 6)
            ln(x0 + sx * 14 * (1 - math.cos(a0)), y0 + sy * 14 * (1 - math.sin(a0)), x0 + sx * 14 * (1 - math.cos(a1)), y0 + sy * 14 * (1 - math.sin(a1)))
    t("OVERDRIVE  TS808", PX(428), PY(752), S * 30, 0.04, zb)
    lx, ly = LAYOUT["led"]; j = jewel(lx, ly, 0.17, M_LEDR)
    for ob in bpy.data.objects:
        if ob.name.startswith(("bezel", "lens")): ob.location.z += 0.55
    if with_parts:
        for key in ("overdrive", "level", "tone"):
            x, y, r = LAYOUT[key]; k = pedal_knob(key, r); k.location = (X(x), Y(y), 0.55); turn(k, 0)


JOBS = [("knob", lambda: pedal_knob("k", LAYOUT["tone"][2]), 107, knob_angles(*ANG), turn)]


def look():
    pl = bpy.data.objects.new("pl", bpy.data.meshes.new("pl")); bm = bmesh.new(); bmesh.ops.create_grid(bm, x_segments=1, y_segments=1, size=4); bm.to_mesh(pl.data); bm.free(); link(pl, M_GREEN)
    pedal_knob("k", 50); return 0.0, 2.0


run("ts808", build, JOBS, look, M_GREEN)
