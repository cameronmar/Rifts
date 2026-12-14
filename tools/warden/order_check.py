"""The vertex-order check. The triangles are run in stored order against a 16-entry vertex cache and
the vertices the GPU has to calculate are counted:
  score (ATVR) = vertices calculated / vertices in the mesh: 1.0 = each once (the best there is);
  Blender exports score ~2 (the Templar pieces 2.15), reorder_mesh.py output 1.0-1.27 (closed, smooth meshes sit higher: a 16-entry cache
  cannot hold a whole strip of their neighbours; their ACMR is ~0.65, excellent). Fails at 1.35.
  Also printed: ACMR = vertices calculated per triangle (3.0 = nothing reused). Its floor is the
  mesh's vertices per triangle, so a mesh cut into many UV islands can't get it low - hence ATVR.
The phone is vertex-bound: the Templar set went from 9 ms a frame to 2.7 ms when reordered (2026-12-05).

Cameron's rule: every model added to the game is run through reorder_mesh.py, and this check passes.

Small meshes (under 2,000 triangles, e.g. the shadow stand-ins from make_lod.py --shadow) pass on
ACMR under 0.7 instead: a closed mesh of a few hundred vertices can't bring ATVR near 1 through a
16-entry cache, and at that size the whole mesh costs fewer vertex runs than one piece of a figure.

Usage: python order_check.py [paths: .glb files or folders, default the game and hero model folders]
          [--limit 1.35] [--all]  (--all: static models too; default skinned only) [--list]
Exits 1 when a model scores at or over the limit, listing them.
"""
import glob, os, sys
from collections import deque
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from glbio import Glb

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
DEFAULT = [os.path.join(ROOT, "app/src/main/assets/models/game"), os.path.join(ROOT, "app/src/main/assets/models/hero")]


def misses(idx, size=16):
    cache, inside, miss = deque(), set(), 0
    for i in idx:
        if i in inside: continue
        miss += 1
        if len(cache) == size: inside.discard(cache.popleft())
        cache.append(i); inside.add(i)
    return miss


def score(path, skinned_only=True):
    """(ATVR, ACMR, triangles) or None when not checked."""
    g = Glb(path); J = g.json
    if skinned_only and not J.get("skins"): return None
    t = m = v = 0
    for mesh in J.get("meshes", []):
        for p in mesh["primitives"]:
            if "indices" not in p or p.get("mode", 4) != 4: continue
            idx = g.read(p["indices"])
            m += misses(idx); t += len(idx) // 3; v += len(set(idx))
    return (m / v, m / t, t) if t else None


def main():
    args = sys.argv[1:]
    limit = float(args[args.index("--limit") + 1]) if "--limit" in args else 1.35
    if "--limit" in args: i = args.index("--limit"); del args[i:i + 2]
    show_all, listing = "--all" in args, "--list" in args
    paths = [a for a in args if not a.startswith("--")] or DEFAULT
    files = []
    for p in paths:
        files += sorted(glob.glob(os.path.join(p, "*.glb"))) if os.path.isdir(p) else [p]
    rows = []
    for f in files:
        s = score(f, not show_all)
        if s: rows.append((s[0], s[1], s[2], os.path.relpath(f, ROOT).replace("\\", "/")))
    bad = [r for r in rows if r[0] >= limit and not (r[2] < 2000 and r[1] < 0.7)]
    if rows: print("score  ACMR    tris  model")
    for r in sorted(rows if listing else bad, reverse=True): print("%.2f  %.2f %7d  %s" % r)
    print("order_check: %d models, %d at or over %.2f%s" % (len(rows), len(bad), limit,
          " - run reorder_mesh.py on them" if bad else " - pass"))
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
