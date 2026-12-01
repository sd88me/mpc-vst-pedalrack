"""The BBD-104 case in Blender (Cycles), seen from straight above: a black powder-coated steel face between two oiled oak
cheeks that stand proud of it (their shadows fall on the face). Printing and controls are added afterwards in 2D.

    blender -b --factory-startup -P panel.py -- scene.json out.png samples ss

scene.json: {"size": [W, H], "cheek": width_px}."""
import json
import os
import sys

import bpy

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import common as c  # noqa: E402

SCENE, OUT, SAMPLES, SS = sys.argv[sys.argv.index("--") + 1:][:4]
S = json.load(open(SCENE))
W, H = S["size"]
CHEEK = S["cheek"]
sc = c.setup(W, H, int(SS), int(SAMPLES))


def box(name, x0, y0, x1, y1, z0, z1, mat, bev):
    """A box in screen pixels (y down) and pixel heights."""
    bpy.ops.mesh.primitive_cube_add(size=1)
    o = bpy.context.active_object
    o.name = name
    o.scale = ((x1 - x0) / 100, (y1 - y0) / 100, (z1 - z0) / 100)
    o.location = (((x0 + x1) / 2 - W / 2) / 100, (H / 2 - (y0 + y1) / 2) / 100, (z0 + z1) / 200)
    bpy.ops.object.transform_apply(scale=True)
    o.data.materials.append(mat)
    if bev:
        c.bevel(o, bev / 100, 4)
    bpy.ops.object.shade_smooth()
    return o


face = c.powder_black()
oak = c.oak()
box("face", CHEEK - 20, -40, W - CHEEK + 20, H + 40, -60, 0, face, 0)
# the cheeks: taller than the face, rounded along their top edges, a little longer than the screen
box("cheek_l", -30, -60, CHEEK, H + 60, -60, 26, oak, 9)
box("cheek_r", W - CHEEK, -60, W + 30, H + 60, -60, 26, oak, 9)
sc.render.filepath = OUT
bpy.ops.render.render(write_still=True)
print("panel: rendered", os.path.basename(OUT))
