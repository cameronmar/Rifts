"""Prints a head preset's natural skin colour for heads.json ("skin"): the median of
its skin texels below the eyes, which the engine gives the body's neck and hands
while the skin swatch is Natural.

Usage: python head_skin.py <hero head.glb> <head_regions.png>
"""
import io, json, sys
import numpy as np
from PIL import Image
from glbio import Glb
from pad_textures import image_bytes

g = Glb(sys.argv[1])
prim = g.json['meshes'][0]['primitives'][0]
P = np.array(g.read(prim['attributes']['POSITION']), float)
UV = np.array(g.read(prim['attributes']['TEXCOORD_0']), float)
mat = g.json['materials'][prim['material']]
src = g.json['textures'][mat['pbrMetallicRoughness']['baseColorTexture']['index']]['source']
tex = np.asarray(Image.open(io.BytesIO(image_bytes(g, src))).convert("RGB"), float) / 255
mask = np.asarray(Image.open(sys.argv[2]).convert("RGB"), float) / 255
at = lambda t: t[(UV[:, 1] % 1 * (t.shape[0] - 1)).astype(int), (UV[:, 0] % 1 * (t.shape[1] - 1)).astype(int)]
c, m = at(tex), at(mask)
y = (P[:, 1] - P[:, 1].min()) / (P[:, 1].max() - P[:, 1].min())
pick = (m[:, 0] > 0.9) & (y > 0.2) & (y < 0.6)
print(json.dumps([round(float(v), 3) for v in np.median(c[pick], 0)]))
