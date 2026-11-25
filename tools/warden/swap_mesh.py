"""Puts a new mesh into a shipped skinned glb, keeping everything else (skeleton,
clips, textures, materials).

For a piece whose game copy was cracked by Blender's Decimate but carries clips
added after it was built (the Beast Men: add_enemy_clips.sh, build_enemy_moves.sh),
so rebuilding it from scratch would drop them. Simplify the source rig with
gltfpack (decimate_piece.py), then swap that mesh in. The source's UVs must be
the target's (same Meshy model): the target's textures are kept.

Joints are matched by name (Meshy's rigged.glb and the retargeted game copy list
them in different orders); the source's bind pose must agree with the target's.

Usage: python swap_mesh.py <source.glb> <target.glb> [out.glb (default: target)]
"""
import os, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from glbio import Glb

DT = {5120: np.int8, 5121: np.uint8, 5122: np.int16, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
N = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}
NORM = {np.uint8: 255.0, np.uint16: 65535.0, np.int8: 127.0, np.int16: 32767.0}


def read(g, i):
    a = g.json["accessors"][i]; bv = g.json["bufferViews"][a["bufferView"]]
    dt = np.dtype(DT[a["componentType"]]).newbyteorder("<"); n = N[a["type"]]
    off = bv.get("byteOffset", 0) + a.get("byteOffset", 0)
    stride = bv.get("byteStride", dt.itemsize * n)
    raw = np.frombuffer(bytes(g.bin), dtype=np.uint8)
    rows = np.stack([raw[off + k * stride: off + k * stride + dt.itemsize * n] for k in range(a["count"])]) \
        if stride != dt.itemsize * n else raw[off: off + a["count"] * stride].reshape(a["count"], -1)
    out = rows.copy().view(dt).reshape(a["count"], n)
    if a.get("normalized"): out = out.astype(np.float32) / NORM[DT[a["componentType"]]]
    return out


def joints(g):
    return [g.json["nodes"][j].get("name") for j in g.json["skins"][0]["joints"]]


def main():
    src, dst = Glb(sys.argv[1]), Glb(sys.argv[2])
    dst.bin = bytearray(dst.bin)
    out = sys.argv[3] if len(sys.argv) > 3 else sys.argv[2]
    for g, p in ((src, sys.argv[1]), (dst, sys.argv[2])):
        if len(g.json["meshes"]) != 1 or len(g.json["meshes"][0]["primitives"]) != 1:
            raise SystemExit("swap_mesh: %s needs one mesh with one primitive" % p)
    sj, dj = joints(src), joints(dst)
    if sorted(sj) != sorted(dj): raise SystemExit("swap_mesh: the joints differ: %s" % (set(sj) ^ set(dj)))
    remap = np.array([dj.index(n) for n in sj], dtype=np.uint16)
    si, di = read(src, src.json["skins"][0]["inverseBindMatrices"]), read(dst, dst.json["skins"][0]["inverseBindMatrices"])
    worst = max(np.abs(si[k] - di[remap[k]]).max() for k in range(len(sj)))
    if worst > 0.01: raise SystemExit("swap_mesh: the bind poses differ (%.4f) - not the same rig" % worst)

    sp, dp = src.json["meshes"][0]["primitives"][0], dst.json["meshes"][0]["primitives"][0]
    data = {k: read(src, sp["attributes"][k]) for k in dp["attributes"]}   # the target's attributes only
    data["JOINTS_0"] = remap[data["JOINTS_0"].astype(np.int64)]
    w = data["WEIGHTS_0"].astype(np.float32); data["WEIGHTS_0"] = w / np.maximum(w.sum(1, keepdims=True), 1e-8)
    idx = read(src, sp["indices"]).reshape(-1)

    J = dst.json
    old = set(dp["attributes"].values()) | {dp["indices"]}
    def add(arr, ctype, typ, target=None, minmax=False):
        arr = np.ascontiguousarray(arr.astype(DT[ctype]))
        while len(dst.bin) % 4: dst.bin += b"\0"
        bv = {"buffer": 0, "byteOffset": len(dst.bin), "byteLength": arr.nbytes}
        if target: bv["target"] = target
        dst.bin += arr.tobytes(); J["bufferViews"].append(bv)
        a = {"bufferView": len(J["bufferViews"]) - 1, "componentType": ctype, "count": len(arr), "type": typ}
        if minmax: a["min"] = arr.min(0).tolist(); a["max"] = arr.max(0).tolist()
        J["accessors"].append(a); return len(J["accessors"]) - 1
    types = {"POSITION": (5126, "VEC3"), "NORMAL": (5126, "VEC3"), "TEXCOORD_0": (5126, "VEC2"),
             "JOINTS_0": (5123, "VEC4"), "WEIGHTS_0": (5126, "VEC4"), "TANGENT": (5126, "VEC4")}
    dp["attributes"] = {k: add(v, *types[k], target=34962, minmax=(k == "POSITION")) for k, v in data.items()}
    dp["indices"] = add(idx, 5125, "SCALAR", target=34963)
    compact(dst, old)
    dst.save(out)
    print("swap_mesh: %s now %d tris, %d verts (joints by name, bind poses within %.4f)"
          % (out, len(idx) // 3, len(data["POSITION"]), worst))


def compact(g, dropped):
    """Drops the given accessors and every buffer view nothing uses any more."""
    J = g.json
    keep = [i for i in range(len(J["accessors"])) if i not in dropped]
    amap = {o: n for n, o in enumerate(keep)}
    J["accessors"] = [J["accessors"][i] for i in keep]
    for m in J["meshes"]:
        for p in m["primitives"]:
            p["attributes"] = {k: amap[v] for k, v in p["attributes"].items()}
            p["indices"] = amap[p["indices"]]
    for s in J.get("skins", []):
        if "inverseBindMatrices" in s: s["inverseBindMatrices"] = amap[s["inverseBindMatrices"]]
    for an in J.get("animations", []):
        for sm in an["samplers"]: sm["input"] = amap[sm["input"]]; sm["output"] = amap[sm["output"]]
    used = sorted({a["bufferView"] for a in J["accessors"] if "bufferView" in a} |
                  {im["bufferView"] for im in J.get("images", []) if "bufferView" in im})
    vmap, views, new_bin = {}, [], bytearray()
    for o in used:
        bv = dict(J["bufferViews"][o]); s = bv.get("byteOffset", 0)
        while len(new_bin) % 4: new_bin += b"\0"
        chunk = bytes(g.bin[s:s + bv["byteLength"]]); bv["byteOffset"] = len(new_bin); new_bin += chunk
        vmap[o] = len(views); views.append(bv)
    for a in J["accessors"]:
        if "bufferView" in a: a["bufferView"] = vmap[a["bufferView"]]
    for im in J.get("images", []):
        if "bufferView" in im: im["bufferView"] = vmap[im["bufferView"]]
    J["bufferViews"] = views; g.bin = new_bin


if __name__ == "__main__":
    main()
