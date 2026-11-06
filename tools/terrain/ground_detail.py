# The ground's tiled detail, built by script:
#   python tools/terrain/ground_detail.py
# -> app/src/main/assets/textures/ground_detail.png (512 x 512, tiles)
#
# The terrain multiplies its colour map by this at two scales (Terrain.cpp):
#   r, g  the relief's normal (x across, y down the image; 0.5 = flat)
#   b     grain around a mid-grey of 0.5: lighter blade tips and pebbles,
#         darker soil between and in the cracks
#   a     255 (opaque: the loader premultiplies by alpha)
# Seen from the game's high camera the ground reads as short grass, stubble
# and stony soil; the normal lets the sun pick out its relief.
import os
import numpy as np

N = 512
rng = np.random.default_rng(17)
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "app", "src", "main", "assets", "textures", "ground_detail.png")
os.makedirs(os.path.dirname(OUT), exist_ok=True)

def tile_noise(cells, octaves=4, seed=0):
    # Tileable value noise: a random grid of cells x cells, smoothly
    # interpolated (wrapping), octaves summed.
    r = np.random.default_rng(seed)
    out = np.zeros((N, N))
    amp, total = 1.0, 0.0
    for o in range(octaves):
        c = cells * (2 ** o)
        g = r.random((c, c))
        y = np.arange(N) * c / N
        y0 = np.floor(y).astype(int); t = y - y0; t = t * t * (3 - 2 * t)
        y1 = (y0 + 1) % c
        rows = g[y0] * (1 - t)[:, None] + g[y1] * t[:, None]          # N x c
        x0 = y0; x1 = y1; tx = t
        layer = rows[:, x0] * (1 - tx)[None, :] + rows[:, x1] * tx[None, :]
        out += layer * amp
        total += amp
        amp *= 0.5
    return out / total

height = np.zeros((N, N))
albedo = np.zeros((N, N))

# Soil: lumpy, with fine cracks (thin valleys of a ridged noise).
soil = tile_noise(8, 5, 1)
ridge = 1.0 - np.abs(tile_noise(16, 3, 2) * 2 - 1)
cracks = np.clip((ridge - 0.93) / 0.07, 0, 1) ** 1.5
height += soil * 0.5 - cracks * 0.35
albedo += (soil - 0.5) * 0.22 - cracks * 0.16

def splat(mask_h, mask_a, cx, cy, h, a):
    # Adds a small stamp (h, a arrays) centred at (cx, cy), wrapping.
    sh, sw = h.shape
    ys = (np.arange(sh) + int(cy) - sh // 2) % N
    xs = (np.arange(sw) + int(cx) - sw // 2) % N
    mask_h[np.ix_(ys, xs)] = np.maximum(mask_h[np.ix_(ys, xs)], h)
    mask_a[np.ix_(ys, xs)] += a

# Pebbles: little domes, a touch lighter than the soil.
peb_h = np.zeros((N, N)); peb_a = np.zeros((N, N))
for _ in range(900):
    r = rng.uniform(1.2, 4.0)
    s = int(np.ceil(r)) * 2 + 3
    yy, xx = np.mgrid[0:s, 0:s] - s // 2
    d = np.sqrt(xx ** 2 + yy ** 2) / r
    dome = np.clip(1 - d * d, 0, 1)
    splat(peb_h, peb_a, rng.integers(0, N), rng.integers(0, N), dome * rng.uniform(0.5, 1.0), dome * rng.uniform(0.03, 0.10))
height = np.maximum(height, peb_h * 0.9 + 0.2)
albedo += peb_a

# Blades: short strokes in clumps, tips lighter, a ridge each.
blade_h = np.zeros((N, N)); blade_a = np.zeros((N, N))
clumps = rng.integers(0, N, (1400, 2))
for cx, cy in clumps:
    base = rng.uniform(0, np.pi * 2)
    for _ in range(rng.integers(3, 8)):
        ang = base + rng.normal(0, 0.5)
        L = rng.uniform(4, 11)
        x0 = cx + rng.normal(0, 3); y0 = cy + rng.normal(0, 3)
        steps = int(L * 2)
        for k in range(steps):
            t = k / steps
            x = int(round(x0 + np.cos(ang) * L * t)) % N
            y = int(round(y0 + np.sin(ang) * L * t)) % N
            blade_h[y, x] = max(blade_h[y, x], 0.6 + 0.4 * t)
            blade_a[y, x] = max(blade_a[y, x], 0.02 + 0.09 * t)
# Soften the strokes a little (3x3 blur, wrapping).
def blur(a):
    return sum(np.roll(np.roll(a, dy, 0), dx, 1) for dy in (-1, 0, 1) for dx in (-1, 0, 1)) / 9.0
blade_h = blur(blade_h) * 1.6
blade_a = blur(blade_a) * 1.6
height = np.maximum(height, blade_h * 0.8 + 0.15)
albedo += blade_a - 0.03

# A broad variation so neighbouring tiles don't look stamped.
broad = tile_noise(2, 2, 9)
albedo += (broad - 0.5) * 0.18

height = blur(height)
# Normal from the height (wrapping central differences).
k = 3.2
dx = (np.roll(height, -1, 1) - np.roll(height, 1, 1)) * k
dy = (np.roll(height, -1, 0) - np.roll(height, 1, 0)) * k
nz = 1.0 / np.sqrt(1 + dx * dx + dy * dy)
nx, ny = -dx * nz, -dy * nz

img = np.zeros((N, N, 4), dtype=np.uint8)
img[..., 0] = np.clip((nx * 0.5 + 0.5) * 255, 0, 255)
img[..., 1] = np.clip((ny * 0.5 + 0.5) * 255, 0, 255)
img[..., 2] = np.clip((0.5 + albedo - albedo.mean()) * 255, 0, 255)
img[..., 3] = 255

try:
    from PIL import Image
    Image.fromarray(img, "RGBA").save(OUT)
except ImportError:
    import cv2
    cv2.imwrite(OUT, img[..., [2, 1, 0, 3]])
print("wrote", OUT, "grain mean", img[..., 2].mean(), "min", img[..., 2].min(), "max", img[..., 2].max())
