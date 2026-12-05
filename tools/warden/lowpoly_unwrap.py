"""Simplifies a welded mesh (quadric collapse, fast-simplification) and UV-unwraps it (xatlas) for
bake_down.py. Both run in the system Python (Blender's has neither: pip install fast-simplification xatlas).
Blender's own Decimate left the detailed orc's fur and plates as overlapping, non-manifold faces
(3,354 vertices for 9,916 triangles) that no unwrapper can cut into sensible charts.

Usage: python lowpoly_unwrap.py <in.npz: positions (n,3), faces (m,3)> <out.npz> <triangles> [resolution=1024]
Writes positions, faces and uvs (per corner: faces*3 rows, in face order).
"""
import sys
import numpy as np
import fast_simplification
import xatlas

d = np.load(sys.argv[1])
target, res = int(sys.argv[3]), int(sys.argv[4]) if len(sys.argv) > 4 else 1024
P, F = d["positions"].astype(np.float32), d["faces"].astype(np.int32)
if len(F) > target:
    P, F = fast_simplification.simplify(P, F, target_reduction=1.0 - target / len(F))
atlas = xatlas.Atlas()
atlas.add_mesh(P.astype(np.float32), F.astype(np.uint32))
co = xatlas.ChartOptions(); co.max_iterations = 4
po = xatlas.PackOptions(); po.resolution = res; po.padding = 4; po.bilinear = True; po.rotate_charts = True
atlas.generate(co, po)
vm, XF, XU = atlas[0]
assert len(XF) == len(F) and (vm[XF] == F).all(), "xatlas reordered faces"
np.savez(sys.argv[2], positions=P, faces=F, uvs=XU[XF].reshape(-1, 2))
print("lowpoly: %d triangles, %d vertices, %d UV charts" % (len(F), len(P), atlas.chart_count))
