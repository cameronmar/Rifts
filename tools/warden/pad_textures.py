"""Re-pads character textures so UV seams don't show as thin light/dark lines.

Meshy fills the gutters between UV islands with a blend of the neighbouring
islands' colours, so bilinear filtering at an island's edge (and mip levels)
pulls in another island's colour - a thin line along every seam, e.g. linen
along the edge of the trousers. This keeps the texels inside the UV
triangles and refills everything else from the nearest covered texels, so
each island's colour runs out past its own edges.

Images are grouped by their bytes across all the given files (gear pieces
cut from one model embed the same image; the engine shares one GPU texture
between identical images), padded once against the union of every file's
UVs that use it, and written back to each file - so they stay identical.
Base colour and normal maps are both padded.

A recolour mask PNG (region_mask.py / head_mask.py) lives in its model's UVs
and has the same seams: pass it as <mask.png>=<model.glb> to pad it too.

Usage: python pad_textures.py <a.glb> [b.glb ...] [mask.png=model.glb ...]
"""
import hashlib, io, sys
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageMath
from glbio import Glb

ROUNDS = 24     # texels of padding grown past each island's edge


def image_bytes(g, img_i):
    bv = g.json["bufferViews"][g.json["images"][img_i]["bufferView"]]
    o = bv.get("byteOffset", 0)
    return bytes(g.bin[o:o + bv["byteLength"]])


def used_images(g):
    """{image index: [uv triangles]} for the images each primitive's material uses."""
    out = {}
    for mesh in g.json.get("meshes", []):
        for prim in mesh["primitives"]:
            if "material" not in prim or "TEXCOORD_0" not in prim["attributes"]: continue
            mat = g.json["materials"][prim["material"]]
            texs = [mat.get("pbrMetallicRoughness", {}).get("baseColorTexture"), mat.get("normalTexture"),
                    mat.get("pbrMetallicRoughness", {}).get("metallicRoughnessTexture")]   # (add_orm.py's material map)
            uv = g.read(prim["attributes"]["TEXCOORD_0"])
            idx = g.read(prim["indices"]) if "indices" in prim else list(range(len(uv)))
            tris = [[uv[idx[k]], uv[idx[k + 1]], uv[idx[k + 2]]] for k in range(0, len(idx) - 2, 3)]
            for t in texs:
                if t is None: continue
                out.setdefault(g.json["textures"][t["index"]]["source"], []).extend(tris)
    return out


def pad(im, tris):
    w, h = im.size
    mask = Image.new("L", im.size, 0)
    d = ImageDraw.Draw(mask)
    for t in tris:
        d.polygon([(u * w, v * h) for u, v in t], fill=255)
    # Drop the rim texels the polygon fill grazes - they hold gutter colour.
    mask = mask.filter(ImageFilter.MinFilter(3))
    covered = sum(mask.histogram()[128:]) / (w * h)
    return grow(im, mask), covered


def grow(im, mask, rounds=ROUNDS):
    """Refills every texel outside mask from the masked texels, growing the
    masked area a texel per round; each new texel takes the mean of the masked
    texels around it (premultiplied box blur / blurred mask)."""
    chans = list(im.split())
    black = Image.new("L", im.size, 0)
    pm = [Image.composite(c, black, mask) for c in chans]
    m = mask
    for r in range(rounds):
        bm = m.filter(ImageFilter.BoxBlur(1))
        new = ImageMath.lambda_eval(lambda a: (a["m"] < 128) * (a["b"] > 2) * 255, m=m, b=bm).convert("L")
        for k in range(len(pm)):
            bc = pm[k].filter(ImageFilter.BoxBlur(1))
            fill = ImageMath.lambda_eval(lambda a: a["c"] * 255 / (a["b"] + (a["b"] < 1)), c=bc.convert("F"), b=bm.convert("F")).convert("L")
            pm[k] = Image.composite(fill, pm[k], new)
        m = ImageChops.lighter(m, new)
    # Anything still unreached keeps its old colour.
    out = [Image.composite(p_, c, m) for p_, c in zip(pm, chans)]
    return Image.merge(im.mode, out)


def main():
    files = [a for a in sys.argv[1:] if "=" not in a]
    for a in sys.argv[1:]:
        if "=" not in a: continue
        png, model = a.split("=", 1)
        tris = [t for ts in used_images(Glb(model)).values() for t in ts]
        im = Image.open(png).convert("RGB")
        padded, covered = pad(im, tris)
        padded.save(png)
        print("pad_textures: %s padded (%.0f%% covered)" % (png, covered * 100))
    glbs = {f: Glb(f) for f in files}
    groups = {}   # hash -> {"bytes", "tris", "uses": [(file, image index)]}
    for f, g in glbs.items():
        for img_i, tris in used_images(g).items():
            data = image_bytes(g, img_i)
            key = hashlib.sha1(data).hexdigest()
            grp = groups.setdefault(key, {"bytes": data, "tris": [], "uses": []})
            grp["tris"].extend(tris); grp["uses"].append((f, img_i))
    for key, grp in groups.items():
        im = Image.open(io.BytesIO(grp["bytes"]))
        im = im.convert("RGB")
        padded, covered = pad(im, grp["tris"])
        buf = io.BytesIO(); padded.save(buf, "JPEG", quality=92); grp["new"] = buf.getvalue()
        print("pad_textures: %s %dx%d, %.0f%% covered, %d files" % (key[:8], im.width, im.height, covered * 100, len(grp["uses"])))
    for f, g in glbs.items():
        repl = {}
        for grp in groups.values():
            for uf, img_i in grp["uses"]:
                if uf == f: repl[img_i] = grp["new"]
        if not repl: continue
        set_images(g, repl)
        g.save(f)


def set_images(g, repl):
    """Replaces images' bytes ({image index: JPEG bytes}), repacking the binary chunk."""
    by_view = {g.json["images"][i]["bufferView"]: data for i, data in repl.items()}
    new_bin, views = bytearray(), []
    for k, view in enumerate(g.json["bufferViews"]):
        view = dict(view)
        chunk = by_view[k] if k in by_view else bytes(g.bin[view.get("byteOffset", 0):view.get("byteOffset", 0) + view["byteLength"]])
        while len(new_bin) % 4: new_bin += b"\0"
        view["byteOffset"] = len(new_bin); view["byteLength"] = len(chunk)
        new_bin += chunk; views.append(view)
    g.json["bufferViews"] = views
    for i in repl: g.json["images"][i]["mimeType"] = "image/jpeg"
    g.bin = new_bin


if __name__ == "__main__":
    main()
