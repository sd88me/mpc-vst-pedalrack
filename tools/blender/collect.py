"""Turn a Blender render folder into the skin's rendered assets: the background scaled to 1280 x 350, each part's frames scaled to 1x and stacked.
   python3 tools/blender/collect.py build/bl_<panel> plugin-chain/skin/rendered/<panel>"""
import glob, os, re, sys
from PIL import Image, ImageChops

src, dst = sys.argv[1], sys.argv[2]
os.makedirs(dst, exist_ok=True)
for kind in ("bg", "full"):   # <panel>_bg.png, <panel>_full.png (several backgrounds, e.g. the strip's per slot: <name>.png each)
    fs = sorted(glob.glob(os.path.join(src, "*_%s.png" % kind)))
    for f in fs:
        im = Image.open(f).convert("RGB"); im = im.resize((im.size[0] // 2, im.size[1] // 2), Image.LANCZOS)
        im.save(os.path.join(dst, (kind if len(fs) == 1 else os.path.basename(f)[:-len("_%s.png" % kind)]) + ".png"), optimize=True)
names = sorted({re.sub(r"_\d+\.png$", "", os.path.basename(f)) for f in glob.glob(os.path.join(src, "*_[0-9][0-9].png"))})
for n in names:
    fr = [Image.open(f).convert("RGBA") for f in sorted(glob.glob(os.path.join(src, n + "_[0-9][0-9].png")))]
    w, h = fr[0].size[0] // 2, fr[0].size[1] // 2
    st = Image.new("RGBA", (w, h * len(fr)), (0, 0, 0, 0))
    # a part's shadow can reach its frame's edge (the light is low): fade the last 10 % of the frame so it never ends in a straight line
    edge = Image.new("L", (w, h), 0); m = max(2, int(0.10 * min(w, h)))
    for y in range(h):
        for x in range(w):
            d = min(x, y, w - 1 - x, h - 1 - y); edge.putpixel((x, y), 255 if d >= m else int(255 * d / m))
    for i, f in enumerate(fr):
        f = f.resize((w, h), Image.LANCZOS); a = ImageChops.multiply(f.getchannel("A"), edge); f.putalpha(a); st.paste(f, (0, i * h))
    st.save(os.path.join(dst, n + ".png"), optimize=True); print(n, len(fr), "frames", w, "px")
