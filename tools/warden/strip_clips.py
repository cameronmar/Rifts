"""Drops a glb's animations and every buffer view only they used (a LOD posed by its full model's bones
carries no clips of its own). Usage: python strip_clips.py <in.glb> <out.glb>"""
import sys
from glbio import Glb

g = Glb(sys.argv[1]); J = g.json
J.pop("animations", None)
used_acc = set()
for m in J["meshes"]:
    for p in m["primitives"]:
        used_acc.update(p["attributes"].values())
        if "indices" in p: used_acc.add(p["indices"])
        for t in p.get("targets", []): used_acc.update(t.values())
for s in J.get("skins", []):
    if "inverseBindMatrices" in s: used_acc.add(s["inverseBindMatrices"])
acc_map, accs = {}, []
for i, a in enumerate(J["accessors"]):
    if i in used_acc: acc_map[i] = len(accs); accs.append(a)
used_views = {a["bufferView"] for a in accs if "bufferView" in a} | {im["bufferView"] for im in J.get("images", []) if "bufferView" in im}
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
for s in J.get("skins", []):
    if "inverseBindMatrices" in s: s["inverseBindMatrices"] = acc_map[s["inverseBindMatrices"]]
g.bin = new_bin
g.save(sys.argv[2])
print("strip_clips: %s, %.2f MB" % (sys.argv[2].replace("\\", "/").split("/")[-1], len(new_bin) / 1e6))
