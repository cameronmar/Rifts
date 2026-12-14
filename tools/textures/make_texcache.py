"""ASTC copies of every image embedded in the game's GLB models.

The GLBs keep their JPEG/PNG images (every tool still reads them). This writes
app/src/main/assets/texc/<fnv64>_<length>.rtx for each unique image; the engine
(TextureAsset::createFromEncodedBytes) hashes the embedded bytes the same way and
uploads the ASTC copy when there is one and the GPU takes ASTC, else decodes as before.

Block size by use: normal maps 5x5 (or 4x4), colour + ORM 6x6. Each image is checked
after compression (PSNR of the full-size level against the original); one that comes
out below the bar is tried at the next smaller block, and if it is still below it gets
no copy at all (keeps its old format) and is listed in the report.

.rtx: b"RTX1", u8 blockX, u8 blockY, u16 mips, then per mip u32 w, u32 h, u32 bytes, data.

  python make_texcache.py [--assets DIR] [--quality 60] [--tiers game[,hero]] [--clean]
Only models/game by default: the hero tier's 2048 maps would add ~157 MB to the APK.
Rerun after any model change (--clean drops copies of images no longer used).
Needs: pip install astc-encoder-py pillow numpy
"""
import argparse, io, json, os, struct, sys, time
from concurrent.futures import ProcessPoolExecutor
import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
ASSETS = os.path.normpath(os.path.join(HERE, "..", "..", "app", "src", "main", "assets"))
BLOCKS = {"normal": [(5, 5), (4, 4)], "color": [(6, 6), (5, 5), (4, 4)], "orm": [(6, 6), (5, 5), (4, 4)]}
PSNR_MIN = {"normal": 34.0, "color": 33.0, "orm": 32.0}


def fnv64_fast(b):
    # FNV-1a 64 over the encoded bytes, as SkeletalModel/TextureAsset hash them
    h = 1469598103934665603
    m = 0xFFFFFFFFFFFFFFFF
    p = 1099511628211
    for x in b:
        h = ((h ^ x) * p) & m
    return h


def glb_images(path):
    with open(path, "rb") as f:
        data = f.read()
    if data[:4] != b"glTF":
        return []
    jlen = struct.unpack_from("<I", data, 12)[0]
    j = json.loads(data[20:20 + jlen])
    bin_off = 20 + jlen + 8
    use = {}
    for m in j.get("materials", []):
        pbr = m.get("pbrMetallicRoughness", {})
        for key, kind in (("normalTexture", "normal"),):
            t = m.get(key)
            if t: use.setdefault(t["index"], kind)
        t = pbr.get("metallicRoughnessTexture")
        if t: use.setdefault(t["index"], "orm")
        t = pbr.get("baseColorTexture")
        if t: use.setdefault(t["index"], "color")
    out = []
    for ti, tex in enumerate(j.get("textures", [])):
        src = tex.get("source")
        if src is None: continue
        img = j["images"][src]
        if "bufferView" not in img: continue
        bv = j["bufferViews"][img["bufferView"]]
        o = bin_off + bv.get("byteOffset", 0)
        out.append((use.get(ti, "color"), data[o:o + bv["byteLength"]]))
    return out


def psnr(a, b):
    d = np.mean((a.astype(np.float32) - b.astype(np.float32)) ** 2)
    return 99.0 if d <= 1e-9 else 10 * np.log10(255.0 ** 2 / d)


def encode(job):
    import astc_encoder as a
    kind, raw, quality = job
    im = Image.open(io.BytesIO(raw)).convert("RGBA")
    w, h = im.size
    rgba = np.asarray(im)
    has_alpha = rgba[..., 3].min() < 255
    # compare only the channels the shader uses: normals/ORM rgb; colour rgb (+a if any)
    ch = 4 if has_alpha else 3
    for bx, by in BLOCKS[kind]:
        flags = a.ASTCConfigFlags(0)
        cfg = a.ASTCConfig(a.ASTCProfile.LDR, bx, by, 1, quality, flags)
        ctx = a.ASTCContext(cfg)
        sw = a.ASTCSwizzle.from_str("RGBA")
        levels = []
        cur = im
        while True:
            cw, chh = cur.size
            comp = ctx.compress(a.ASTCImage(a.ASTCType.U8, cw, chh, 1, cur.tobytes()), sw)
            levels.append((cw, chh, comp))
            if cw == 1 and chh == 1: break
            cur = cur.resize((max(1, cw // 2), max(1, chh // 2)), Image.BOX)
        # check the top level
        out = a.ASTCImage(a.ASTCType.U8, w, h, 1, b"\0" * (w * h * 4))
        ctx.decompress(levels[0][2], out, sw)
        dec = np.frombuffer(out.data, np.uint8).reshape(h, w, 4)
        q = psnr(rgba[..., :ch], dec[..., :ch])
        if q >= PSNR_MIN[kind]:
            blob = b"RTX1" + struct.pack("<BBH", bx, by, len(levels))
            for lw, lh, c in levels:
                blob += struct.pack("<III", lw, lh, len(c)) + c
            return (bx, by, q, blob, w, h)
        last = (bx, by, q)
    return (None, None, last[2], None, w, h)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--assets", default=ASSETS)
    ap.add_argument("--quality", type=float, default=60)
    ap.add_argument("--clean", action="store_true")
    ap.add_argument("--report", default=None)
    ap.add_argument("--tiers", default="game", help="game, or game,hero (hero adds ~157 MB to the APK)")
    args = ap.parse_args()
    outdir = os.path.join(args.assets, "texc")
    os.makedirs(outdir, exist_ok=True)
    seen = {}
    tiers = args.tiers.split(",")
    for root, _, files in os.walk(os.path.join(args.assets, "models")):
        rel = os.path.relpath(root, os.path.join(args.assets, "models")).replace(os.sep, "/")
        if rel.split("/")[0] not in tiers: continue
        for fn in files:
            if not fn.endswith(".glb"): continue
            p = os.path.join(root, fn)
            for kind, raw in glb_images(p):
                key = (fnv64_fast(raw), len(raw))
                if key not in seen:
                    seen[key] = [kind, raw, [os.path.relpath(p, args.assets)]]
                else:
                    seen[key][2].append(os.path.relpath(p, args.assets))
                    if kind == "normal": seen[key][0] = "normal"
    names = {"%016x_%d.rtx" % k for k in seen}
    if args.clean:
        for fn in os.listdir(outdir):
            if fn.endswith(".rtx") and fn not in names: os.remove(os.path.join(outdir, fn))
    todo = [(k, v) for k, v in seen.items() if not os.path.exists(os.path.join(outdir, "%016x_%d.rtx" % k))]
    print("images: %d unique, %d to encode" % (len(seen), len(todo)), flush=True)
    t0 = time.time()
    report = []
    raw_bytes = comp_bytes = 0
    with ProcessPoolExecutor(max(1, (os.cpu_count() or 2) - 1)) as ex:
        futs = {k: ex.submit(encode, (v[0], v[1], args.quality)) for k, v in todo}
        for i, (k, f) in enumerate(futs.items()):
            bx, by, q, blob, w, h = f.result()
            kind, _, users = seen[k]
            if blob is None:
                report.append("KEPT  %-6s %4dx%-4d psnr %.1f  %s" % (kind, w, h, q, users[0]))
            else:
                with open(os.path.join(outdir, "%016x_%d.rtx" % k), "wb") as fo: fo.write(blob)
                report.append("ASTC  %-6s %4dx%-4d %dx%d psnr %.1f  %s" % (kind, w, h, bx, by, q, users[0]))
                raw_bytes += w * h * 4 * 4 // 3
                comp_bytes += len(blob)
            if i % 10 == 0: print("  %d/%d  %.0fs" % (i + 1, len(todo), time.time() - t0), flush=True)
    report.sort()
    txt = "\n".join(report) + "\nencoded this run: GPU %.0f MB -> %.0f MB\n" % (raw_bytes / 1e6, comp_bytes / 1e6)
    print(txt)
    if args.report:
        with open(args.report, "w") as f: f.write(txt)


if __name__ == "__main__":
    main()
