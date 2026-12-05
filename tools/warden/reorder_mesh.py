"""Reorders a model's triangles and vertices for the GPU's vertex cache (meshoptimizer), keeping every
attribute's bytes exactly - nodes, skin, animations, images and materials untouched.

Why (2026-12-05, phone test of the detailed Templar set): meshes exported by Blender (Meshy models
through gear_fit, bake_down.py, and most of the older models) come out in an order the phone's GPU
can't reuse work from (order_check.py scores ~2.8). The new Templar set (40k vertices) cost ~9 ms a
frame as exported and ~2.7 ms reordered: same vertices, same textures.

For each triangle primitive: meshoptimizer's vertex-cache order for the triangles, then the vertices
renumbered in first-use order (vertex fetch); every attribute (and morph target) is copied vertex by
vertex as raw bytes, so 16-bit cover masks, float weights etc. are exactly as before. Vertices no
triangle uses are dropped. The result is checked: the same triangles with the same corners.

NOTE: vertex order changes, so tools that pair two files vertex by vertex (add_cover_set.py's two
bodies, weld_refit.py's male/female twins) must be given files from the same source (refit before
reordering, then reorder both). The pre-reorder models are in 3D Assets/_pre_reorder_2026-12-05/.

Usage: python reorder_mesh.py <in.glb> [out.glb]   (default: in place)
Needs: pip install meshoptimizer numpy. Then order_check.py should pass.
"""
import os, sys
import numpy as np
import meshoptimizer as mo
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from glbio import Glb

_SIZE = {5126: 4, 5125: 4, 5123: 2, 5121: 1, 5122: 2, 5120: 1}
_N = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4, 'MAT4': 16}


def raw_rows(g, i):
    """An accessor's elements as a (count, element bytes) uint8 array."""
    a = g.json["accessors"][i]
    if "sparse" in a or "bufferView" not in a: raise ValueError("sparse or empty accessor")
    bv = g.json["bufferViews"][a["bufferView"]]
    es = _SIZE[a["componentType"]] * _N[a["type"]]
    st = bv.get("byteStride", es)
    off = bv.get("byteOffset", 0) + a.get("byteOffset", 0)
    buf = np.frombuffer(bytes(g.bin), np.uint8)
    rows = np.lib.stride_tricks.as_strided(buf[off:], shape=(a["count"], es), strides=(st, 1))
    return np.array(rows)


def add_raw(g, rows, like, target):
    """Appends rows (count, element bytes) as a new accessor shaped like accessor `like`."""
    while len(g.bin) % 4: g.bin += b"\0"
    off = len(g.bin); g.bin += rows.tobytes()
    bv = {"buffer": 0, "byteOffset": off, "byteLength": len(rows) * rows.shape[1]}
    if target: bv["target"] = target
    g.json["bufferViews"].append(bv)
    a = {k: v for k, v in like.items() if k in ("componentType", "type", "normalized")}
    a.update(bufferView=len(g.json["bufferViews"]) - 1, count=len(rows))
    g.json["accessors"].append(a)
    return len(g.json["accessors"]) - 1


def compact(g):
    """Drops accessors and buffer views nothing references any more and repacks the binary."""
    J = g.json
    used_acc = set()
    for m in J["meshes"]:
        for p in m["primitives"]:
            used_acc.update(p["attributes"].values())
            if "indices" in p: used_acc.add(p["indices"])
            for t in p.get("targets", []): used_acc.update(t.values())
    for s in J.get("skins", []):
        if "inverseBindMatrices" in s: used_acc.add(s["inverseBindMatrices"])
    for a in J.get("animations", []):
        for smp in a["samplers"]: used_acc.update((smp["input"], smp["output"]))
    acc_map, accs = {}, []
    for i, a in enumerate(J["accessors"]):
        if i in used_acc: acc_map[i] = len(accs); accs.append(a)
    used_views = {a["bufferView"] for a in accs if "bufferView" in a} | \
                 {im["bufferView"] for im in J.get("images", []) if "bufferView" in im}
    view_map, views, new_bin = {}, [], bytearray()
    for k, v in enumerate(J["bufferViews"]):
        if k not in used_views: continue
        o = v.get("byteOffset", 0); chunk = g.bin[o:o + v["byteLength"]]
        while len(new_bin) % 4: new_bin += b"\0"
        v = dict(v); v["byteOffset"] = len(new_bin); new_bin += chunk
        view_map[k] = len(views); views.append(v)
    for a in accs:
        if "bufferView" in a: a["bufferView"] = view_map[a["bufferView"]]
    for im in J.get("images", []):
        if "bufferView" in im: im["bufferView"] = view_map[im["bufferView"]]
    J["accessors"], J["bufferViews"] = accs, views
    for m in J["meshes"]:
        for p in m["primitives"]:
            p["attributes"] = {k: acc_map[v] for k, v in p["attributes"].items()}
            if "indices" in p: p["indices"] = acc_map[p["indices"]]
            for t in p.get("targets", []):
                for k in t: t[k] = acc_map[t[k]]
    for s in J.get("skins", []):
        if "inverseBindMatrices" in s: s["inverseBindMatrices"] = acc_map[s["inverseBindMatrices"]]
    for a in J.get("animations", []):
        for smp in a["samplers"]: smp["input"], smp["output"] = acc_map[smp["input"]], acc_map[smp["output"]]
    g.bin = new_bin


def triangle_set(pos, idx):
    """Each triangle as its three corner positions, rotated to start at the smallest (winding kept)."""
    t = pos[idx.reshape(-1, 3)]                       # (tris, 3, 3)
    keys = [tuple(map(tuple, np.round(tri, 6))) for tri in t]
    out = []
    for k in keys:
        r = min(range(3), key=lambda s: k[s])
        out.append(k[r:] + k[:r])
    return sorted(out)


def reorder(src, dst):
    g = Glb(src); J = g.json
    prims = [p for m in J["meshes"] for p in m["primitives"]]
    uses = {}
    for p in prims:
        for a in list(p["attributes"].values()) + [v for t in p.get("targets", []) for v in t.values()]:
            uses[a] = uses.get(a, 0) + 1
    before = after = done = 0
    for p in prims:
        if "indices" not in p or p.get("mode", 4) != 4: continue
        accs = list(p["attributes"].values()) + [v for t in p.get("targets", []) for v in t.values()]
        if any(uses[a] > 1 for a in accs):
            print("reorder_mesh: %s: a primitive shares vertex data with another - left as it is" % os.path.basename(src))
            continue
        idx = np.array(g.read(p["indices"]), np.uint32)
        nv = J["accessors"][p["attributes"]["POSITION"]]["count"]
        opt = np.zeros_like(idx); mo.optimize_vertex_cache(opt, idx, len(idx), nv)
        remap = np.zeros(nv, np.uint32); n_new = mo.optimize_vertex_fetch_remap(remap, opt, len(opt), nv)
        new_idx = remap[opt]
        order = np.full(n_new, -1, np.int64)
        used = remap != 0xFFFFFFFF
        order[remap[used]] = np.nonzero(used)[0]        # new vertex -> old vertex
        pos_old = np.array(g.read(p["attributes"]["POSITION"]), np.float64)
        def new_attr(acc, target):
            rows = raw_rows(g, acc)[order]
            k = add_raw(g, rows, J["accessors"][acc], target)
            if "min" in J["accessors"][acc]:
                vals = np.array(g.read(k), np.float64).reshape(len(rows), -1)
                J["accessors"][k]["min"] = vals.min(0).tolist(); J["accessors"][k]["max"] = vals.max(0).tolist()
            return k
        p["attributes"] = {name: new_attr(acc, 34962) for name, acc in p["attributes"].items()}
        for t in p.get("targets", []):
            for name in list(t): t[name] = new_attr(t[name], None)
        ict = J["accessors"][p["indices"]]["componentType"]
        if ict == 5123 and n_new > 65535: ict = 5125
        p["indices"] = g.append(new_idx.tolist(), 5121 if ict == 5121 and n_new <= 255 else ict, "SCALAR", 34963)
        pos_new = np.array(g.read(p["attributes"]["POSITION"]), np.float64)
        if triangle_set(pos_old, idx) != triangle_set(pos_new, new_idx):
            raise SystemExit("reorder_mesh: %s: triangles changed - nothing written" % src)
        before += nv; after += n_new; done += 1
    if not done:
        print("reorder_mesh: %s: nothing to reorder" % os.path.basename(src)); return
    compact(g)
    g.save(dst)
    print("reorder_mesh: %s, %d -> %d vertices (%d unused dropped)" % (os.path.basename(dst), before, after, before - after))


if __name__ == "__main__":
    reorder(sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else sys.argv[1])
