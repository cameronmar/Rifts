"""A lighter copy of a skinned piece for the game tier: the mesh decimated
(edge collapse, keeping UVs and skin weights) and the images shrunk, written
as a complete glb (unlike make_lod.py, which strips the images for a LOD
that borrows the full piece's).

Usage: blender -b -P decimate_piece.py -- <in.glb> <out.glb> <ratio> [tex=1024]
"""
import bpy, os, shutil, subprocess, sys
HERE = os.path.dirname(os.path.abspath(__file__))

argv = sys.argv[sys.argv.index("--") + 1:]
src, dst, ratio = argv[0], argv[1], float(argv[2])
tex = int(argv[3]) if len(argv) > 3 else 1024

bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=src)
for o in bpy.data.objects:
    if o.type != 'MESH': continue
    bpy.context.view_layer.objects.active = o
    mod = o.modifiers.new("dec", 'DECIMATE')
    mod.decimate_type = 'COLLAPSE'; mod.ratio = ratio
    bpy.ops.object.modifier_apply(modifier="dec")
    print("decimate_piece: %s -> %d tris" % (os.path.basename(src), len(o.data.polygons)))
bpy.ops.export_scene.gltf(filepath=dst, export_format='GLB', export_image_format='AUTO', export_skins=True,
                          export_animations=False, export_yup=True, export_apply=True)

# Images back at the asked size (the exporter keeps the originals) - in the
# system Python, which has PIL; Blender's doesn't.
subprocess.check_call([shutil.which("python") or "python", "-c", """
import io, sys
sys.path.insert(0, sys.argv[1])
from glbio import Glb
from pad_textures import image_bytes, set_images
from PIL import Image
dst, tex = sys.argv[2], int(sys.argv[3])
g = Glb(dst); repl = {}
for k in range(len(g.json.get("images", []))):
    im = Image.open(io.BytesIO(image_bytes(g, k))).convert("RGB")
    if im.width > tex:
        im = im.resize((tex, tex), Image.LANCZOS)
        buf = io.BytesIO(); im.save(buf, "JPEG", quality=92); repl[k] = buf.getvalue()
if repl: set_images(g, repl); g.save(dst)
print("decimate_piece: wrote", dst, "images at", tex)
""", HERE, dst, str(tex)])
