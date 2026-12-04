"""The panels of the units that came from Analog Spice (DST-1, TS808, VCF-101, VCF-JUNO, VCF-PROFIT), drawn by that repo's own skin code
(plugin-chain/skin/pages.py: the Blender-rendered pedals and filter plates, the ports' knobs and faders) and handed to a pedal's tabs.py as a
1280 x 350 background and its moving parts, each with every frame it can show.

    import spice_panel
    bg, parts = spice_panel.panel("distortion")       # distortion, overdrive, four_pole, mono, juno
    parts: [dict(key="K3", cx, cy (in the 350 px panel), w, h, kind="knob"|"pos"|"fader"|"state"|"toggle", frames=[RGBA...], default=index)]

The panels are kept here, exported (common/skin/assets/spice/<name>/: bg.png, parts.json, one strip per part), so the skins build without
Analog Spice. `python3 tools/spice_panel.py export [name ...]` exports them again from Analog Spice's checkout (ANALOGSPICE, default
~/mpc-vst-analogspice, with its renders in plugin-chain/skin/rendered/), for when a panel is changed there."""
import json
import os
import sys

from PIL import Image

STORE = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "common", "skin", "assets", "spice")

AS = os.environ.get("ANALOGSPICE", os.path.expanduser("~/mpc-vst-analogspice"))
SKIN = os.path.join(AS, "plugin-chain", "skin")

_pages = None


def pages():
    global _pages
    if _pages is None:
        if not os.path.isdir(SKIN):
            sys.exit("need Analog Spice's checkout for the panels (ANALOGSPICE, now %s)" % AS)
        sys.path.insert(0, SKIN)
        cwd = os.getcwd()
        os.chdir(SKIN)
        try:
            import pages as pg
        finally:
            os.chdir(cwd)
        _pages = pg
    return _pages


DRAWERS = {"distortion": "distortion_panel", "overdrive": "overdrive_panel", "four_pole": "four_pole_panel", "mono": "mono_panel",
           "juno": "juno_panel"}


def panel(name):
    d = os.path.join(STORE, name)
    if os.path.exists(os.path.join(d, "parts.json")):
        bg = Image.open(os.path.join(d, "bg.png")).convert("RGBA")
        parts = json.load(open(os.path.join(d, "parts.json")))
        for p in parts:
            st = Image.open(os.path.join(d, p["key"] + ".png")).convert("RGBA")
            p["frames"] = [st.crop((0, i * p["h"], p["w"], (i + 1) * p["h"])) for i in range(p["n"])]
        return bg, parts
    return draw(name)


def export(name):
    bg, parts = draw(name)
    return save(name, bg, parts)


def save(name, bg, parts):
    """Store a panel (or a whole page: tools/spice_pages.py) as common/skin/assets/spice/<name>/: bg.png, parts.json, a strip per part."""
    d = os.path.join(STORE, name)
    os.makedirs(d, exist_ok=True)
    bg.save(os.path.join(d, "bg.png"), optimize=True)
    meta = []
    for p in parts:
        w = max(f.width for f in p["frames"])
        h = max(f.height for f in p["frames"])
        st = Image.new("RGBA", (w, h * len(p["frames"])), (0, 0, 0, 0))
        for i, f in enumerate(p["frames"]):
            st.alpha_composite(f, ((w - f.width) // 2, i * h + (h - f.height) // 2))
        st.save(os.path.join(d, p["key"] + ".png"), optimize=True)
        meta.append({k: p[k] for k in ("key", "cx", "cy", "kind", "default")} | {"w": w, "h": h, "n": len(p["frames"])})
    json.dump(meta, open(os.path.join(d, "parts.json"), "w"), indent=1)
    return len(meta)


def draw(name):
    P = pages()
    cwd = os.getcwd()
    os.chdir(SKIN)
    try:
        pg = P.Page(transparent=True, y0=0)
        getattr(P, DRAWERS[name])(pg, 0)
        return pg.im.crop((0, 0, P.W, 350)), parts_of(P, pg)
    finally:
        os.chdir(cwd)


def parts_of(P, pg):
    """A drawn page's moving parts, each with every frame it can show (run inside Analog Spice's skin folder)."""
    parts = []
    for p in pg.parts:
        kind = p["kind"]
        if p.get("frames"):
            frames = list(p["frames"])
        elif p.get("imgs"):
            frames = list(p["imgs"])
        elif p.get("img"):
            frames = [p["img"](a) for a in range(p.get("n") or 2)]
        elif kind == "knob":
            frames = [pg.frame(p, a) for a in P.knob_angles(*p["angles"])]
        elif kind == "pos":
            frames = [pg.frame(p, a) for a in p["angles"]]
        else:
            frames = [pg.frame(p, a) for a in range(p.get("n") or 2)]
        if kind == "toggle" and p.get("bid") == 0:
            frames = frames[::-1]   # imgs are (not chosen, chosen); bid 0 = chosen when the value is 0
        frames = [f.convert("RGBA") for f in frames]
        d = p["default"]
        if kind == "pos" and p.get("angles") and d not in range(len(frames)):
            d = min(range(len(p["angles"])), key=lambda i: abs(p["angles"][i] - d))
        parts.append(dict(key=p["key"], cx=p["cx"], cy=p["cy"], w=frames[0].width, h=frames[0].height, kind=kind, frames=frames,
                          default=int(d) if isinstance(d, (int, float)) else 0))
    return parts


if __name__ == "__main__":
    if sys.argv[1:2] == ["export"]:
        for n in sys.argv[2:] or DRAWERS:
            print(n, export(n), "parts")
        sys.exit()
    for n in sys.argv[1:] or DRAWERS:
        bg, parts = panel(n)
        print(n, bg.size, [(p["key"], p["kind"], len(p["frames"]), round(p["cx"]), round(p["cy"])) for p in parts])
