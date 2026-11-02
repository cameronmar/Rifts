"""Resets a head's colour texture to the Meshy bust's original. Repeated padding and
decimation left dark lines on every seam (a thin island's texels went to its dark
neighbour); the original has almost none. Run seam_normals.py --colour next.

Usage: python head_colour.py <head.glb> <bust model.glb>
"""
import io, sys
from PIL import Image
from glbio import Glb
from pad_textures import image_bytes, set_images


def colour_image(g):
    prim = g.json['meshes'][0]['primitives'][0]
    mat = g.json['materials'][prim['material']]
    return g.json['textures'][mat['pbrMetallicRoughness']['baseColorTexture']['index']]['source']


g, bust = Glb(sys.argv[1]), Glb(sys.argv[2])
src = colour_image(g)
size = Image.open(io.BytesIO(image_bytes(g, src))).size
im = Image.open(io.BytesIO(image_bytes(bust, colour_image(bust)))).convert("RGB")
if im.size != size: im = im.resize(size, Image.LANCZOS)
b = io.BytesIO()
im.save(b, "JPEG", quality=95)
set_images(g, {src: b.getvalue()})
g.save(sys.argv[1])
print("head_colour: %s from %s at %dx%d" % (sys.argv[1], sys.argv[2], *size))
