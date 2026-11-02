"""Clears the thin bright lines Meshy leaves in normal maps along UV island edges
(they shade as cracks on a face). Texels within REACH of an island's edge are
refilled from the map further in - nothing else changes.

Usage: python seam_normals.py [--colour] <model.glb>...
  --colour: the base colour instead, a narrower band (a seam's dark line).
"""
import io, sys
import numpy as np
from PIL import Image, ImageDraw
from glbio import Glb
from pad_textures import grow, image_bytes, set_images

REACH = 5   # texels either side of a seam, at 2048 (scaled with the map)


def main():
    colour = "--colour" in sys.argv
    reach = 2 if colour else REACH
    for f in (a for a in sys.argv[1:] if not a.startswith("--")):
        g = Glb(f)
        repl = {}
        for prim in (p for m in g.json['meshes'] for p in m['primitives']):
            mat = g.json['materials'][prim['material']]
            tex = mat['pbrMetallicRoughness'].get('baseColorTexture') if colour else mat.get('normalTexture')
            if tex is None: continue
            src = g.json['textures'][tex['index']]['source']
            im = Image.open(io.BytesIO(image_bytes(g, src))).convert("RGB")
            w, h = im.size
            UV = np.array(g.read(prim['attributes']['TEXCOORD_0']), float)
            I = np.array(g.read(prim['indices'])).reshape(-1, 3)
            # An island's edge: a UV edge only one triangle uses.
            key = np.round(UV * 1e5).astype(np.int64)
            ids = key[:, 0] * 200003 + key[:, 1]
            edges = {}
            for t in I:
                for a, b in ((t[0], t[1]), (t[1], t[2]), (t[2], t[0])):
                    e = edges.setdefault((min(ids[a], ids[b]), max(ids[a], ids[b])), [0, a, b])
                    e[0] += 1
            mask = Image.new("L", im.size, 255)
            d = ImageDraw.Draw(mask)
            width = max(3, int(round(2 * reach * w / 2048)) + 1)
            seams = [(a, b) for c, a, b in edges.values() if c == 1]
            for a, b in seams:
                d.line([(UV[a, 0] * w, UV[a, 1] * h), (UV[b, 0] * w, UV[b, 1] * h)], fill=0, width=width)
            repl[src] = grow(im, mask, rounds=width)
            print("seam_normals: %s %dx%d, %d seam edges" % (f, w, h, len(seams)))
        out = {}
        for src, im in repl.items():
            b = io.BytesIO()
            im.save(b, "JPEG", quality=95)
            out[src] = b.getvalue()
        if out:
            set_images(g, out)
            g.save(f)


main()
