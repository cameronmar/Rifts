"""Closes the seams refit_gear.py opens in the female gear.

refit_gear.py moves each vertex of a male piece onto the female body and pushes
it out of her skin, smoothing the push over each connected patch. Blender's
importer splits every UV seam into separate vertices, so the two sides of a seam
are different patches and get different pushes: the female pieces came out with
seams up to 2 cm apart (holes along every seam). The refit keeps the male
piece's vertex order, so the vertices that share a position in the male piece
are put back on one position (their average), and their normals averaged.

Usage: python weld_refit.py <male piece.glb> <female piece.glb> [...pairs]
       python weld_refit.py --all <models/game dir>   (every *_f.glb with a male twin of the same layout)
"""
import glob, os, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from glbio import Glb
from swap_mesh import read


def write(g, i, arr):
    a = g.json["accessors"][i]; bv = g.json["bufferViews"][a["bufferView"]]
    off = bv.get("byteOffset", 0) + a.get("byteOffset", 0)
    n = arr.shape[1]; stride = bv.get("byteStride", 4 * n)
    raw = np.frombuffer(g.bin, dtype=np.uint8, count=len(g.bin))   # a view: writes go into g.bin
    for c in range(n):
        col = np.ascontiguousarray(arr[:, c].astype("<f4")).view(np.uint8).reshape(-1, 4)
        idx = off + np.arange(len(arr)) * stride + 4 * c
        for b in range(4): raw[idx + b] = col[:, b]
    if "min" in a: a["min"] = arr.min(0).tolist(); a["max"] = arr.max(0).tolist()


def weld(male_path, female_path):
    m, f = Glb(male_path), Glb(female_path)
    f.bin = bytearray(f.bin)
    pm_, pf_ = m.json["meshes"][0]["primitives"][0], f.json["meshes"][0]["primitives"][0]
    pm, pf = read(m, pm_["attributes"]["POSITION"]), read(f, pf_["attributes"]["POSITION"]).astype(np.float64)
    if len(pm) != len(pf) or not np.array_equal(read(m, pm_["indices"]), read(f, pf_["indices"])):
        return "skip (not the male piece's layout)"
    q = np.round(pm / 1e-5).astype(np.int64)
    _, g = np.unique(q, axis=0, return_inverse=True); g = g.ravel()
    cnt = np.bincount(g).astype(np.float64)
    before = 0.0
    lo = np.full((g.max() + 1, 3), np.inf); hi = -lo.copy()
    np.minimum.at(lo, g, pf); np.maximum.at(hi, g, pf); before = np.linalg.norm(hi - lo, axis=1).max()
    mean = np.zeros((g.max() + 1, 3)); np.add.at(mean, g, pf); mean /= cnt[:, None]
    write(f, pf_["attributes"]["POSITION"], mean[g])
    if "NORMAL" in pf_["attributes"]:
        nf = read(f, pf_["attributes"]["NORMAL"]).astype(np.float64)
        # Only seams where the male piece's normals agree are smooth: keep hard edges hard.
        nm = read(m, pm_["attributes"]["NORMAL"]).astype(np.float64)
        nsum = np.zeros((g.max() + 1, 3)); np.add.at(nsum, g, nm)
        smooth = (np.linalg.norm(nsum, axis=1) / cnt) > 0.999
        acc = np.zeros((g.max() + 1, 3)); np.add.at(acc, g, nf)
        acc /= np.maximum(np.linalg.norm(acc, axis=1, keepdims=True), 1e-9)
        nf = np.where(smooth[g][:, None], acc[g], nf)
        write(f, pf_["attributes"]["NORMAL"], nf)
    f.save(female_path)
    return "welded %d seam points (widest gap was %.1f mm)" % (int((cnt > 1).sum()), before * 1000)


def main():
    if sys.argv[1] == "--all":
        d = sys.argv[2]
        pairs = [(p[:-6] + ".glb", p) for p in sorted(glob.glob(os.path.join(d, "*_f.glb"))) if os.path.exists(p[:-6] + ".glb")]
    else:
        a = sys.argv[1:]; pairs = list(zip(a[0::2], a[1::2]))
    for male, female in pairs:
        print("weld_refit: %s: %s" % (os.path.basename(female), weld(male, female)))


if __name__ == "__main__":
    main()
