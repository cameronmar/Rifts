"""A lighter copy of a skinned piece for the game tier: the mesh simplified by
meshoptimizer (gltfpack, keeping UVs and skin weights) and the images shrunk,
written as a complete glb (unlike make_lod.py, which strips the images for a
LOD that borrows the full piece's).

Until 2026-11-25 this was Blender's Decimate, which cracked every seam open
(the game heads had ~one open edge per triangle - dark flecks on faces in
cutscene close-ups); see make_lod.py for why. Ratios are not the same as
Blender's: a Meshy bust (78k tris) at 0.075 gives the game head's ~5.9k.

Usage: python decimate_piece.py <in.glb> <out.glb> <ratio> [tex=1024] [--error=E] [--images-from=<glb>]
   --images-from: take the images from another copy with the same UVs (the old game piece -
   e.g. the heads, whose hero copy has AO baked in that the game copies don't have).
"""
import io, os, subprocess, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from glbio import Glb
from pad_textures import image_bytes, set_images
from make_lod import gltfpack_cmd, joint_names, triangles

argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
opts = dict(a[2:].split("=", 1) for a in argv if a.startswith("--"))
pos = [a for a in argv if not a.startswith("--")]
src, dst, ratio = pos[0], pos[1], float(pos[2])
tex = int(pos[3]) if len(pos) > 3 else 1024
error = opts.get("error", "0.02")

r = subprocess.run(gltfpack_cmd() + ["-i", src, "-o", dst, "-si", str(ratio), "-se", error, "-noq", "-kn", "-km"],
                   capture_output=True, text=True)
if r.returncode != 0 or not os.path.exists(dst):
    raise SystemExit("decimate_piece: gltfpack failed on %s:\n%s%s" % (src, r.stdout, r.stderr))
g = Glb(dst)
g.json.pop("animations", None)   # (the piece is posed by the body's bones; see make_lod.strip_images)
if joint_names(Glb(src)) != joint_names(g):
    raise SystemExit("decimate_piece: %s's joints changed order - run match_joints.py" % dst)


def role_images(G):
    """image index per material slot, e.g. {('head','base'): 1, ('head','normal'): 0}"""
    J, out = G.json, {}
    for m in J.get("materials", []):
        pbr = m.get("pbrMetallicRoughness", {})
        for role, t in (("base", pbr.get("baseColorTexture")), ("mr", pbr.get("metallicRoughnessTexture")),
                        ("normal", m.get("normalTexture")), ("occlusion", m.get("occlusionTexture"))):
            if t is not None: out[(m.get("name"), role)] = J["textures"][t["index"]]["source"]
    return out


repl = {}
if "images-from" in opts:
    other = Glb(opts["images-from"])
    mine, theirs = role_images(g), role_images(other)
    for key, k in mine.items():
        if key not in theirs: raise SystemExit("decimate_piece: %s has no %s image" % (opts["images-from"], key))
        repl[k] = image_bytes(other, theirs[key])
else:
    from PIL import Image
    for k in range(len(g.json.get("images", []))):
        im = Image.open(io.BytesIO(image_bytes(g, k))).convert("RGB")
        if im.width > tex:
            im = im.resize((tex, tex), Image.LANCZOS)
            buf = io.BytesIO(); im.save(buf, "JPEG", quality=92); repl[k] = buf.getvalue()
if repl: set_images(g, repl)
g.save(dst)
print("decimate_piece: wrote %s %d -> %d tris, images %s" % (dst, triangles(Glb(src)), triangles(g),
                                                           "from " + opts["images-from"] if "images-from" in opts else "at %d" % tex))
