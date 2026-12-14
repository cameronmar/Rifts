"""Shrinks every image embedded in a GLB to at most --px on its longest side, as JPEG (quality 92).

For the hero tier of a Meshy --detail model: Meshy embeds 4K maps, the hero files ship 2048
(make_texcache.py leaves the hero tier uncompressed, so 4K would cost ~4x the GPU memory).
Images already that small are left as they are.

Usage: python resize_images.py <in.glb> <out.glb> [--px 2048]
"""
import io, sys
from PIL import Image
from glbio import Glb
from pad_textures import set_images


def main():
    a = [x for x in sys.argv[1:] if not x.startswith("--")]
    px = int(sys.argv[sys.argv.index("--px") + 1]) if "--px" in sys.argv else 2048
    if "--px" in sys.argv: a.remove(str(px))
    src, dst = a[0], a[1]
    g = Glb(src)
    repl = {}
    for i, im in enumerate(g.json.get("images", [])):
        bv = g.json["bufferViews"][im["bufferView"]]
        o = bv.get("byteOffset", 0)
        img = Image.open(io.BytesIO(bytes(g.bin[o:o + bv["byteLength"]])))
        if max(img.size) <= px: continue
        s = px / max(img.size)
        img = img.convert("RGB").resize((round(img.width * s), round(img.height * s)), Image.LANCZOS)
        buf = io.BytesIO(); img.save(buf, "JPEG", quality=92, subsampling=0)
        repl[i] = buf.getvalue()
        print("image", i, "->", img.size)
    if repl: set_images(g, repl)
    g.save(dst)


if __name__ == "__main__":
    main()
