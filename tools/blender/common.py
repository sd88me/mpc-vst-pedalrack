"""BBD-104's Blender helpers (tools/blender/panel.py): the render settings, the studio light, the materials of the
case (powder-coated face, oak cheeks). The controls are not modelled: they are the existing CA-72 / Model-72 pictures,
laid on the render by skin/make_skin.py. 1 Blender unit = 100 screen pixels; the camera looks straight down
(orthographic). Run inside the Blender image (mpc-vst-acid303's tools/blender/Dockerfile: Blender 4.2 LTS, Cycles)."""
import math

import bpy
from mathutils import Vector


def setup(w, h, ss, samples, transparent=False):
    """w x h screen pixels, rendered at ss render pixels per screen pixel."""
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    sc.cycles.device = "CPU"
    sc.cycles.samples = samples
    sc.cycles.use_adaptive_sampling = True
    sc.cycles.use_denoising = True
    sc.cycles.denoiser = "OPENIMAGEDENOISE"
    sc.view_settings.view_transform = "Standard"
    sc.view_settings.look = "None"
    sc.render.image_settings.file_format = "PNG"
    sc.render.image_settings.color_mode = "RGBA" if transparent else "RGB"
    sc.render.film_transparent = transparent
    sc.render.resolution_x, sc.render.resolution_y = w * ss, h * ss
    cam_d = bpy.data.cameras.new("cam")
    cam_d.type = "ORTHO"
    cam_d.ortho_scale = max(w, h) / 100.0
    cam = bpy.data.objects.new("cam", cam_d)
    cam.location = (0, 0, 30)
    sc.collection.objects.link(cam)
    sc.camera = cam
    world(sc)
    lights(sc)
    return sc


def world(sc):
    """A dim studio: a gradient sky for the chrome to mirror, dark below."""
    w = bpy.data.worlds.new("studio")
    sc.world = w
    w.use_nodes = True
    nt = w.node_tree
    tc = nt.nodes.new("ShaderNodeTexCoord")
    sep = nt.nodes.new("ShaderNodeSeparateXYZ")
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    nt.links.new(tc.outputs["Generated"], sep.inputs[0])
    nt.links.new(sep.outputs[2], ramp.inputs[0])
    el = ramp.color_ramp.elements
    el[0].position, el[0].color = 0.0, (0.01, 0.01, 0.012, 1)
    el[1].position, el[1].color = 1.0, (0.55, 0.56, 0.58, 1)
    e = el.new(0.6)
    e.color = (0.16, 0.16, 0.17, 1)
    nt.links.new(ramp.outputs[0], nt.nodes["Background"].inputs[0])
    nt.nodes["Background"].inputs[1].default_value = 0.6


def area(sc, name, loc, size, power, color=(1, 1, 1), size_y=None, at=(0, 0, 0)):
    d = bpy.data.lights.new(name, "AREA")
    d.size = size
    if size_y:
        d.shape, d.size_y = "RECTANGLE", size_y
    d.energy, d.color = power, color
    o = bpy.data.objects.new(name, d)
    o.location = loc
    o.rotation_euler = (Vector(at) - o.location).to_track_quat("-Z", "Y").to_euler()
    sc.collection.objects.link(o)


def lights(sc):
    # Blender units round the plugin area's centre. The key light's direction matches the shadows the skin's library
    # draws under the controls (down and to the right).
    area(sc, "key", (-7.5, 5.5, 6.0), 3.0, 420, (1.0, 0.96, 0.92))     # top left: the shadows fall down-right
    area(sc, "soft", (0.0, 3.0, 12.0), 16.0, 380, size_y=8.0)          # the broad light the face's sheen comes from
    area(sc, "fill", (8.0, -4.0, 6.5), 7.0, 110, (0.90, 0.93, 1.0))
    area(sc, "rim", (2.0, 8.0, 2.5), 10.0, 60, size_y=1.5)             # the glint on top edges


# ------------------------------------------------------------------------------------------------------------ materials
def nodes(m):
    m.use_nodes = True
    nt = m.node_tree
    return nt, nt.nodes.new, nt.links.new, nt.nodes["Principled BSDF"]


def noise(nt, N, L, scale, detail, coord="Object"):
    tc = N("ShaderNodeTexCoord")
    n = N("ShaderNodeTexNoise")
    n.inputs["Scale"].default_value = scale
    n.inputs["Detail"].default_value = detail
    L(tc.outputs[coord], n.inputs["Vector"])
    return n.outputs["Fac"]


def maprange(N, L, src, lo, hi, fmin=0.3, fmax=0.7):
    r = N("ShaderNodeMapRange")
    r.inputs["From Min"].default_value, r.inputs["From Max"].default_value = fmin, fmax
    r.inputs["To Min"].default_value, r.inputs["To Max"].default_value = lo, hi
    L(src, r.inputs["Value"])
    return r.outputs["Result"]


def powder_black():
    """The face: black textured powder coat, satin, a fine orange-peel."""
    m = bpy.data.materials.new("powder")
    nt, N, L, b = nodes(m)
    fine = noise(nt, N, L, 260.0, 3)
    tone = maprange(N, L, noise(nt, N, L, 0.6, 2), 0.0075, 0.0095)
    b.inputs["Base Color"].default_value = (0.013, 0.013, 0.014, 1)
    c = N("ShaderNodeCombineColor")
    L(tone, c.inputs[0]); L(tone, c.inputs[1]); L(tone, c.inputs[2])
    L(c.outputs[0], b.inputs["Base Color"])
    L(maprange(N, L, fine, 0.58, 0.72), b.inputs["Roughness"])
    b.inputs["Specular IOR Level"].default_value = 0.35
    bump = N("ShaderNodeBump")
    bump.inputs["Strength"].default_value = 0.25
    bump.inputs["Distance"].default_value = 0.003
    L(fine, bump.inputs["Height"])
    L(bump.outputs["Normal"], b.inputs["Normal"])
    return m


def oak():
    """The cheeks: oiled oak, its grain running along the cheek (y), rays and pores, an orange-brown stain."""
    m = bpy.data.materials.new("oak")
    nt, N, L, b = nodes(m)
    tc = N("ShaderNodeTexCoord")
    mp = N("ShaderNodeMapping")
    mp.inputs["Scale"].default_value = (4.0, 0.22, 4.0)       # long in y: the grain
    L(tc.outputs["Object"], mp.inputs["Vector"])
    warp = N("ShaderNodeTexNoise")
    warp.inputs["Scale"].default_value = 2.0
    warp.inputs["Detail"].default_value = 3
    L(mp.outputs[0], warp.inputs["Vector"])
    add = N("ShaderNodeVectorMath")
    add.operation = "ADD"
    sc_ = N("ShaderNodeVectorMath")
    sc_.operation = "SCALE"
    sc_.inputs["Scale"].default_value = 0.35
    L(warp.outputs["Color"], sc_.inputs[0])
    L(mp.outputs[0], add.inputs[0]); L(sc_.outputs[0], add.inputs[1])
    wave = N("ShaderNodeTexWave")
    wave.wave_type = "BANDS"
    wave.bands_direction = "X"
    wave.inputs["Scale"].default_value = 3.0
    wave.inputs["Distortion"].default_value = 11.0
    wave.inputs["Detail"].default_value = 3
    L(add.outputs[0], wave.inputs["Vector"])
    ramp = N("ShaderNodeValToRGB")
    el = ramp.color_ramp.elements
    el[0].position, el[0].color = 0.2, (0.16, 0.045, 0.010, 1)
    el[1].position, el[1].color = 0.9, (0.42, 0.15, 0.035, 1)
    e = el.new(0.55)
    e.color = (0.30, 0.095, 0.020, 1)
    L(wave.outputs["Fac"], ramp.inputs[0])
    pores = N("ShaderNodeTexNoise")
    pores.inputs["Scale"].default_value = 140.0
    pmap = N("ShaderNodeMapping")
    pmap.inputs["Scale"].default_value = (6.0, 0.25, 6.0)
    L(tc.outputs["Object"], pmap.inputs["Vector"])
    L(pmap.outputs[0], pores.inputs["Vector"])
    mix = N("ShaderNodeMix")
    mix.data_type = "RGBA"
    mix.blend_type = "MULTIPLY"
    L(maprange(N, L, pores.outputs["Fac"], 0.0, 0.55, 0.55, 0.75), mix.inputs[0])
    L(ramp.outputs[0], mix.inputs[6])
    mix.inputs[7].default_value = (0.35, 0.2, 0.1, 1)
    L(mix.outputs[2], b.inputs["Base Color"])
    b.inputs["Roughness"].default_value = 0.38
    b.inputs["Coat Weight"].default_value = 0.25
    b.inputs["Coat Roughness"].default_value = 0.2
    bump = N("ShaderNodeBump")
    bump.inputs["Strength"].default_value = 0.25
    L(wave.outputs["Fac"], bump.inputs["Height"])
    L(bump.outputs["Normal"], b.inputs["Normal"])
    return m


def plastic(name, color, rough=0.32, spec=0.5):
    m = bpy.data.materials.new(name)
    nt, N, L, b = nodes(m)
    b.inputs["Base Color"].default_value = (*color, 1)
    b.inputs["Roughness"].default_value = rough
    b.inputs["Specular IOR Level"].default_value = spec
    return m


def metal(name, color, rough, aniso=0.0, radial=False):
    """Metal; radial=True brushes it in circles round the object's z axis (a knob's machined cap)."""
    m = bpy.data.materials.new(name)
    nt, N, L, b = nodes(m)
    b.inputs["Base Color"].default_value = (*color, 1)
    b.inputs["Metallic"].default_value = 1.0
    b.inputs["Roughness"].default_value = rough
    if aniso:
        b.inputs["Anisotropic"].default_value = aniso
        if radial:
            t = N("ShaderNodeTangent")
            t.direction_type = "RADIAL"
            t.axis = "Z"
            L(t.outputs[0], b.inputs["Tangent"])
        fine = noise(nt, N, L, 900.0, 2)
        L(maprange(N, L, fine, rough * 0.8, rough * 1.25), b.inputs["Roughness"])
    return m


def emission(name, color, strength):
    m = bpy.data.materials.new(name)
    nt, N, L, b = nodes(m)
    b.inputs["Base Color"].default_value = (*color, 1)
    b.inputs["Emission Color"].default_value = (*color, 1)
    b.inputs["Emission Strength"].default_value = strength
    b.inputs["Roughness"].default_value = 0.15
    return m


def glass_led(name, color):
    """An unlit LED: a tinted, cloudy dome."""
    m = bpy.data.materials.new(name)
    nt, N, L, b = nodes(m)
    b.inputs["Base Color"].default_value = (*color, 1)
    b.inputs["Roughness"].default_value = 0.12
    b.inputs["Transmission Weight"].default_value = 0.6
    b.inputs["Subsurface Weight"].default_value = 0.3
    return m


def link(sc, name, me, mat, smooth=None):
    if smooth is not None:
        me.shade_smooth()
        me.set_sharp_from_angle(angle=math.radians(smooth))
    me.materials.append(mat)
    o = bpy.data.objects.new(name, me)
    sc.collection.objects.link(o)
    return o


def bevel(o, width, segments=3):
    md = o.modifiers.new("bevel", "BEVEL")
    md.width = width
    md.segments = segments
    md.limit_method = "ANGLE"
    return o
