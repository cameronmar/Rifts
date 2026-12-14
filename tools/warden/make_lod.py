"""Low-detail copies of skinned pieces (bodies, gear, head presets, enemies) for
figures seen small and many at once - the camp's people, allies, town workers,
far enemies. Each mesh is simplified by meshoptimizer (gltfpack) and written
next to the original as <name>_lod.glb without images: the engine draws a LOD
with the full piece's textures (SkeletalModel::shareTextures).

Why gltfpack and not Blender's Decimate (used until 2026-11-25): Blender's glTF
importer leaves every UV/normal seam as separate vertices, so the collapse
thinned each side of a seam on its own and every seam opened into a crack -
every LOD had about one open edge per triangle and the camp's people looked
shredded. Welding first closed the cracks but the collapse then gave seam
corners the other island's UVs (smeared texture). meshoptimizer keeps seam
vertex pairs together and only keeps original vertices, so the surface stays
closed and the UVs exact. A piece whose UVs are in many small islands (the
Meshy heads) can't reach the ratio without breaking them; it stops where it
must (a head at 0.1 ends near 0.65) - never pass -sa, it shreds the texture.

Since 2026-11-25 the camera's near figures (within Renderer::kFigureFullNear, 5 m) wear the full
pieces, so a LOD is only seen from further off: the error limit is 3% (--error=E), which takes the
Meshy heads to ~1.7k triangles and leaves pinholes nobody sees at that distance.

--shadow (14 Dec perf pass): <name>_shadow.glb instead, a stand-in drawn only into the sun's shadow
map. A shadow has no texture, so seams don't matter: -sa collapses straight across them and the Regal
Beasts went from 10-13k triangles to 1-1.6k (their _lod copies stopped at 0.65-0.91). The engine draws
it with the full model's bones and normalization (Renderer::regalRig, GpuSkinner::setShadowStandIn).

Usage: python make_lod.py <ratio> [--error=E] [--shadow] <piece.glb>...
   (or, as before, blender -b -P make_lod.py -- <ratio> <piece.glb>...)
Needs gltfpack 1.x: $GLTFPACK, gltfpack on PATH, or npx (fetches gltfpack@1.2.0).
"""
import os, shutil, subprocess, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from glbio import Glb

GLTFPACK_VERSION = "1.2.0"


def gltfpack_cmd():
    if os.environ.get("GLTFPACK"): return [os.environ["GLTFPACK"]]
    if shutil.which("gltfpack"): return [shutil.which("gltfpack")]
    npx = shutil.which("npx") or shutil.which("npx.cmd")
    if npx: return [npx, "--yes", "gltfpack@" + GLTFPACK_VERSION]
    raise SystemExit("make_lod: no gltfpack (set GLTFPACK, or install node for npx)")


def joint_names(g):
    return [g.json['nodes'][j].get('name') for j in g.json['skins'][0]['joints']] if g.json.get('skins') else []


def triangles(g):
    return sum(g.json['accessors'][p['indices']]['count'] // 3 for m in g.json['meshes'] for p in m['primitives'])


def strip_images(path):
    """No images (the full piece's are shared) and no animations (a LOD is posed
    by the full piece's bones; gltfpack keeps a body's 357 clips: 5.5 MB)."""
    g = Glb(path)
    J = g.json
    J.pop("animations", None)
    keep = {}   # old accessor index -> new
    def ref(i):
        if i not in keep: keep[i] = len(keep)
        return keep[i]
    for mesh in J["meshes"]:
        for p in mesh["primitives"]:
            p["attributes"] = {k: ref(v) for k, v in p["attributes"].items()}
            if "indices" in p: p["indices"] = ref(p["indices"])
            for t in p.get("targets", []):
                for k in t: t[k] = ref(t[k])
    for s in J.get("skins", []):
        if "inverseBindMatrices" in s: s["inverseBindMatrices"] = ref(s["inverseBindMatrices"])
    old = J["accessors"]
    J["accessors"] = [old[i] for i, _ in sorted(keep.items(), key=lambda kv: kv[1])]
    for m in J.get("materials", []):
        for k in ("normalTexture", "occlusionTexture", "emissiveTexture"): m.pop(k, None)
        pbr = m.get("pbrMetallicRoughness", {})
        pbr.pop("baseColorTexture", None); pbr.pop("metallicRoughnessTexture", None)
    used = sorted({a["bufferView"] for a in J["accessors"] if "bufferView" in a})
    new_bin, vmap, views = bytearray(), {}, []
    for old in used:
        bv = dict(J["bufferViews"][old])
        data = bytes(g.bin[bv.get("byteOffset", 0):bv.get("byteOffset", 0) + bv["byteLength"]])
        while len(new_bin) % 4: new_bin += b"\0"
        bv["byteOffset"] = len(new_bin); new_bin += data
        vmap[old] = len(views); views.append(bv)
    for a in J["accessors"]:
        if "bufferView" in a: a["bufferView"] = vmap[a["bufferView"]]
    for k in ("images", "textures", "samplers"): J.pop(k, None)
    J["bufferViews"] = views
    g.bin = new_bin
    g.save(path)


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    ratio = float(argv[0])
    error = next((a.split("=", 1)[1] for a in argv[1:] if a.startswith("--error=")), "0.03")
    shadow = "--shadow" in argv
    cmd = gltfpack_cmd()
    for src in [a for a in argv[1:] if not a.startswith("--")]:
        out = src[:-4] + ("_shadow.glb" if shadow else "_lod.glb")
        # -noq: plain floats (the engine reads no quantized attributes); -kn/-km: names and
        # materials kept; -se: how far the surface may move (fraction of the piece's size).
        flags = ["-sa"] if shadow else ["-se", error]   # (never -sa for a drawn LOD: it shreds the texture)
        r = subprocess.run(cmd + ["-i", src, "-o", out, "-si", str(ratio)] + flags + ["-noq", "-kn", "-km"],
                           capture_output=True, text=True)
        if r.returncode != 0 or not os.path.exists(out):
            raise SystemExit("make_lod: gltfpack failed on %s:\n%s%s" % (src, r.stdout, r.stderr))
        strip_images(out)
        full, lod = Glb(src), Glb(out)
        # The engine poses a LOD with the full piece's bones by index.
        if joint_names(full) != joint_names(lod):
            raise SystemExit("make_lod: %s's joints changed order - run match_joints.py" % out)
        print("lod: %s %d -> %d tris (%.2f)" % (os.path.basename(out), triangles(full), triangles(lod),
                                                 triangles(lod) / max(1, triangles(full))))


if __name__ == "__main__":   # (decimate_piece.py imports the helpers)
    main()
