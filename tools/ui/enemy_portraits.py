"""The Enemy Cards' portraits, rendered from the game's own enemy models (Blender: bpy, Cycles).
Usage: python enemy_portraits.py <models/game dir> <out dir> [name ...]   -> <race slug>.png, 256 px"""
import bpy, math, os, sys
from mathutils import Vector
M, OUT = sys.argv[1], sys.argv[2]
#  out name: (model, idle clip to stand in, how much of the body's height is in view, yaw of the camera, light)
WHO = {"orc": ("orc_footsoldier", .34, 30, 2.1), "lizardman": ("lizardman", .32, 48, 1.3), "frost_troll": ("frost_troll", .46, 24, 1),
       "bog_lizardman": ("bog_lizard", .34, 34, 1.4), "bouda": ("bouda", .38, 32, 1.3), "kobold": ("kobold", .42, 30, 1.2),
       "werewolf": ("werewolf", .36, 38, 1.9), "fallen": ("fallen", .28, 18, 1.5), "wolf": ("wolf", .8, 38, 1.2)}
os.makedirs(OUT, exist_ok=True)
for name in sys.argv[3:] or WHO:
    model, share, yaw, gain = WHO[name]
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=os.path.join(M, model + ".glb"))
    sc = bpy.context.scene
    arm = next(o for o in bpy.data.objects if o.type == "ARMATURE")
    acts = {a.name.lower(): a for a in bpy.data.actions}
    idle = next((a for k, a in acts.items() if "breathe" in k), None) or next((a for k, a in acts.items() if "idle" in k), None)
    for t in (arm.animation_data.nla_tracks if arm.animation_data else []): t.mute = True
    if idle:
        arm.animation_data.action = idle
        if hasattr(arm.animation_data, "action_slot") and idle.slots: arm.animation_data.action_slot = idle.slots[0]
        sc.frame_set(int(idle.frame_range[0]) + 2)
    print(name, "clip", idle.name if idle else sorted(acts)[:30])
    for m in bpy.data.materials:
        if m.node_tree:
            for n in m.node_tree.nodes:
                if n.type == "BSDF_PRINCIPLED":
                    for l in list(n.inputs["Metallic"].links): m.node_tree.links.remove(l)
                    n.inputs["Metallic"].default_value = .15
    dg = bpy.context.evaluated_depsgraph_get()
    pts = []
    for o in bpy.data.objects:
        if o.type != "MESH" or o.name.startswith("Icosphere"): continue
        if not any(m.type == "ARMATURE" for m in o.modifiers): o.hide_render = True; continue
        e = o.evaluated_get(dg); me = e.to_mesh(); pts += [e.matrix_world @ v.co for v in list(me.vertices)[::7]]; e.to_mesh_clear()
    lo = Vector(min(p[i] for p in pts) for i in range(3)); hi = Vector(max(p[i] for p in pts) for i in range(3)); H = hi.z - lo.z
    heads = [b for b in arm.pose.bones if "head" in b.name.lower() and "end" not in b.name.lower() and "top" not in b.name.lower()]
    hb = heads[0] if heads else None
    by = {b.name.lower(): arm.matrix_world @ b.head for b in arm.pose.bones}   # (joints only: these rigs' bone tails run metres long)
    face = 0.0
    if "head_end" in by:
        at = (by["head"] + by["head_end"]) / 2
        f = by["headfront"] - by["head"]; face = math.atan2(f.x, -f.y)   # which way it looks
    else: at = by[hb.name.lower()] if hb else Vector(((lo.x + hi.x) / 2, (lo.y + hi.y) / 2, hi.z - H * .12))
    view = H * share
    target = Vector((at.x, at.y, at.z - view * (.16 if name != "wolf" else .05)))
    a = face + math.radians(yaw); d = Vector((math.sin(a), -math.cos(a), .10)).normalized()
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam")); sc.collection.objects.link(cam); sc.camera = cam
    cam.data.lens = 85; cam.data.sensor_width = 36
    cam.location = target + d * (view / (36 / 85)); cam.rotation_euler = (target - cam.location).to_track_quat("-Z", "Y").to_euler()
    def light(kind, off, energy, color, size):
        l = bpy.data.lights.new(kind, "AREA"); l.energy = energy * gain * view * view; l.color = color; l.size = size * view
        o = bpy.data.objects.new(kind, l); sc.collection.objects.link(o); r = cam.rotation_euler.to_matrix()
        o.location = target + r @ (Vector(off) * view); o.rotation_euler = (target - o.location).to_track_quat("-Z", "Y").to_euler()
    light("key", (-1.1, 1.2, 1.5), 95, (1, .86, .68), .7)      # warm, high on the left
    light("fill", (1.5, .1, 1.3), 22, (.62, .74, 1), 1.4)
    light("rim", (1.2, .9, -1.4), 170, (.5, .7, 1), .6)         # cold, from behind: the kit's blue gems
    light("rim2", (-1.4, .5, -1.2), 70, (1, .62, .3), .6)
    w = bpy.data.worlds.new("w"); sc.world = w; w.use_nodes = True; w.node_tree.nodes["Background"].inputs[0].default_value = (.10, .11, .15, 1); w.node_tree.nodes["Background"].inputs[1].default_value = .5
    sc.render.engine = "CYCLES"; sc.cycles.samples = 48; sc.cycles.use_denoising = True; sc.cycles.device = "CPU"
    sc.render.film_transparent = True; sc.render.resolution_x = sc.render.resolution_y = 384
    sc.view_settings.view_transform = "Standard"; sc.render.image_settings.file_format = "PNG"; sc.render.image_settings.color_mode = "RGBA"
    sc.render.filepath = os.path.join(OUT, name + "_raw.png"); bpy.ops.render.render(write_still=True)

    # On the kit's dark blue, a soft light behind the head, square: the card frames it.
    from PIL import Image, ImageFilter
    import numpy as np
    raw = Image.open(sc.render.filepath).convert("RGBA").resize((256, 256), Image.LANCZOS)
    y, x = np.mgrid[0:256, 0:256] / 255.0
    g = np.clip(1 - np.hypot(x - .5, (y - .42) * 1.1) / .72, 0, 1)[..., None] ** 1.3
    bg = np.array([12, 14, 22]) + g * np.array([52, 60, 84])
    im = Image.fromarray(bg.astype("uint8")).convert("RGBA")
    sh = Image.new("RGBA", im.size, (4, 5, 9, 255)); im.paste(sh, (3, 4), raw.getchannel("A").filter(ImageFilter.GaussianBlur(7)).point(lambda v: int(v * .7)))
    im = Image.alpha_composite(im, raw)
    v = np.asarray(im.convert("RGB")).astype(float); fade = 1 - .55 * np.clip((y - .72) / .28, 0, 1)[..., None]
    Image.fromarray((v * fade).clip(0, 255).astype("uint8")).save(os.path.join(OUT, name + ".png")); os.remove(sc.render.filepath)
