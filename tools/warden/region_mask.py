"""Region mask for recolouring a character's skin, hair and eyes in the engine.

    python tools/warden/region_mask.py <body.glb> <out.png> [size]

Reads the body's base-colour texture and writes a mask in its UV space:
R = skin, G = hair (and brows/beard), B = eyes, soft 0..1 weights. Prints the
mean luminance of each region's texels - the skinned shader recolours a texel
as target * (luminance / region mean), so shading in the texture survives;
put the printed means in Renderer.cpp's kRegionRefLuma.
"""
import colorsys, io, json, struct, sys
from PIL import Image, ImageFilter


def base_color_image(path):
    b = open(path, 'rb').read()
    jl = struct.unpack('<I', b[12:16])[0]
    j = json.loads(b[20:20 + jl])
    o = 20 + jl
    binary = b[o + 8:o + 8 + struct.unpack('<I', b[o:o + 4])[0]]
    tex = j['materials'][0]['pbrMetallicRoughness']['baseColorTexture']['index']
    bv = j['bufferViews'][j['images'][j['textures'][tex]['source']]['bufferView']]
    start = bv.get('byteOffset', 0)
    return Image.open(io.BytesIO(binary[start:start + bv['byteLength']])).convert('RGB')


def ramp(x, a, b):  # 0 at a, 1 at b
    return max(0.0, min(1.0, (x - a) / (b - a)))


def main(src, out, size=512):
    im = base_color_image(src).resize((size, size), Image.LANCZOS)
    px = im.load()
    mask = Image.new('RGB', (size, size))
    mp = mask.load()
    sums = [[0.0, 0.0] for _ in range(3)]
    for y in range(size):
        for x in range(size):
            r, g, b = px[x, y]
            h, s, v = colorsys.rgb_to_hsv(r / 255, g / 255, b / 255)
            warm = h < 0.14 or h > 0.95
            skin = hair = eye = 0.0
            if warm and v > 0.12:
                # Hue separates them, shaded or not: skin runs 8-20 degrees
                # (pinkish), hair 24-32 (yellower brown). Every warm texel is
                # one or the other.
                deg = ((h + 0.5) % 1.0 - 0.5) * 360
                hair = ramp(deg, 19, 24) * (1 - ramp(v, 0.72, 0.82))
                skin = 1 - hair
            elif s < 0.12 and 0.22 < v < 0.8:
                eye = 1.0
            luma = (0.299 * r + 0.587 * g + 0.114 * b) / 255
            for k, w in enumerate((skin, hair, eye)):
                sums[k][0] += w * luma
                sums[k][1] += w
            mp[x, y] = (int(skin * 255), int(hair * 255), int(eye * 255))
    mask.filter(ImageFilter.GaussianBlur(1)).save(out)
    means = [round(t / max(n, 1e-6), 3) for t, n in sums]
    print('region mean luma (skin, hair, eyes):', means)


if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2], int(sys.argv[3]) if len(sys.argv) > 3 else 512)
