"""Flattens a model's normal map on chosen faces (soft edge), leaving colour and the rest alone.

Why (2026-12-06, the detailed werewolf): bake_down's light cloak doesn't follow the full model's cloak
closely, so its baked normal map came out in blocks on the cloak's back (with or without the full model's
own normal map, at 1024 or 2048). The colour bake there is clean and carries the weave, so the cloak
back simply gets a flat normal.

Faces are picked by their centre inside --box (mesh space, metres, Y up, model facing +Z) and their
normal pointing along --facing (e.g. -z) by more than --cos. Their UV triangles are painted flat in the
normal image, feathered by --feather px. Run after bake_down/add_orm, before reorder_mesh (or after:
only the image changes).

Usage: python flatten_normals.py <in.glb> <out.glb> --box x0,x1,y0,y1,z0,z1 [--facing -z] [--cos 0.5]
       [--feather 6]
"""
import io, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFilter
from glbio import Glb
from pad_textures import set_images

args = sys.argv[1:]
def opt(name, default=None):
    if name in args:
        i = args.index(name); v = args[i + 1]; del args[i:i + 2]; return v
    return default
box = np.array([float(x) for x in opt("--box").split(",")]).reshape(3, 2)
facing = opt("--facing", "-z"); cosmin = float(opt("--cos", "0.5")); feather = int(opt("--feather", "6"))
src, dst = args
axis = np.zeros(3); axis["xyz".index(facing[-1])] = -1.0 if facing.startswith("-") else 1.0

g = Glb(src)
prim = g.json["meshes"][0]["primitives"][0]; at = prim["attributes"]
mat = g.json["materials"][prim.get("material", 0)]
nt = mat.get("normalTexture")
if nt is None: sys.exit("flatten_normals: no normal map")
P = np.array(g.read(at["POSITION"])); UV = np.array(g.read(at["TEXCOORD_%d" % nt.get("texCoord", 0)]))
F = np.array(g.read(prim["indices"]), int).reshape(-1, 3)
c = P[F].mean(1)
fn = np.cross(P[F[:, 1]] - P[F[:, 0]], P[F[:, 2]] - P[F[:, 0]])
fn /= np.maximum(np.linalg.norm(fn, axis=1, keepdims=True), 1e-12)
inside = np.all((c >= box[:, 0]) & (c <= box[:, 1]), axis=1)
pick = inside & (fn @ axis > cosmin)
print("flatten_normals: %d of %d faces" % (pick.sum(), len(F)))

img_i = g.json["textures"][nt["index"]]["source"]
im = g.json["images"][img_i]; bv = g.json["bufferViews"][im["bufferView"]]
data = bytes(g.bin[bv.get("byteOffset", 0):bv.get("byteOffset", 0) + bv["byteLength"]])
N = Image.open(io.BytesIO(data)).convert("RGB"); w, h = N.size
mask = Image.new("L", (w, h), 0); dr = ImageDraw.Draw(mask)
for f in F[pick]:
    dr.polygon([(UV[k, 0] * w, UV[k, 1] * h) for k in f], fill=255)
if feather:
    mask = mask.filter(ImageFilter.MaxFilter(3)).filter(ImageFilter.GaussianBlur(feather / 2))
flat = Image.new("RGB", (w, h), (128, 128, 255))
out = Image.composite(flat, N, mask)
print("flatten_normals: %.1f%% of the %dx%d normal map flattened" % (100 * (np.array(mask) > 127).mean(), w, h))
buf = io.BytesIO()
out.save(buf, "JPEG", quality=95)   # set_images stores JPEG
set_images(g, {img_i: buf.getvalue()})
g.save(dst)
print("flatten_normals: wrote", dst)
