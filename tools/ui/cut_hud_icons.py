"""Cuts tools/ui/src/hud_icons_sheet.png (Meshy, 29 Nov 2026, 9 credits) into the HUD's icons, and lights the
joystick's ring for the ultimate meter. Rerun after changing the sheet."""
import os
import numpy as np
from PIL import Image, ImageFilter
H = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(H, '..', '..', 'app', 'src', 'main', 'res', 'drawable-nodpi')
NAMES = [['act_parry', 'act_magic', 'act_dodge'], ['act_roll', 'hud_target', 'hud_quests'], ['hud_auto', 'loot_gold', 'hud_ultimate']]
sheet = Image.open(os.path.join(H, 'src', 'hud_icons_sheet.png')).convert('RGB')
W = sheet.size[0]; c = W / 3
for r, row in enumerate(NAMES):
    for k, name in enumerate(row):
        cell = sheet.crop((int(k * c), int(r * c), int((k + 1) * c), int((r + 1) * c)))
        A = np.array(cell).astype(float)
        bg = np.median(np.concatenate([A[:8].reshape(-1, 3), A[-8:].reshape(-1, 3)]), 0)
        far = np.abs(A - bg).max(2) > 48
        ys, xs = np.where(far)
        cx, cy = (xs.min() + xs.max()) / 2, (ys.min() + ys.max()) / 2
        # A round icon: the art's furthest corner sits just inside the soft edge.
        half = min(np.sqrt((xs - cx) ** 2 + (ys - cy) ** 2).max() * 1.05, c * 0.62)
        side = int(2 * half)
        im = Image.new('RGB', (side, side), tuple(int(x) for x in bg))
        im.paste(cell, (int(half - cx), int(half - cy)))
        im = im.resize((192, 192), Image.LANCZOS)
        yy, xx = np.mgrid[0:192, 0:192]
        d = np.sqrt((xx - 95.5) ** 2 + (yy - 95.5) ** 2) / 96
        a = np.clip((1.0 - d) / 0.07, 0, 1)
        Image.fromarray(np.dstack([np.array(im), (a * 255).astype('uint8')])).save(os.path.join(OUT, name + '.png'))
# The ring, lit: gold-hot metal with a glow bleeding off it.
XH = OUT.replace('drawable-nodpi', 'drawable-xhdpi')
ring = Image.open(os.path.join(XH, 'ui_joystick_ring.png')).convert('RGBA')
pad = 30
big = Image.new('RGBA', (ring.size[0] + 2 * pad, ring.size[1] + 2 * pad)); big.paste(ring, (pad, pad))
A = np.array(big).astype(float) / 255
lum = A[..., :3].max(2) ** 0.75
hot = np.dstack([np.clip(lum * 1.55 + 0.10, 0, 1), np.clip(lum * 1.22 + 0.02, 0, 1), np.clip(lum * 0.55, 0, 1)])
blue = (A[..., 2] > A[..., 0] * 1.25) & (A[..., 2] > 0.35)
hot[blue] = np.clip(A[..., :3][blue] * 1.5 + 0.2, 0, 1)                 # the gems burn blue
glow = np.array(Image.fromarray((A[..., 3] * 255).astype('uint8')).filter(ImageFilter.GaussianBlur(11))).astype(float) / 255
a = np.maximum(A[..., 3], glow * 0.75)
rgb = hot * A[..., 3:4] + np.array([1.0, 0.66, 0.18]) * (1 - A[..., 3:4])
Image.fromarray((np.dstack([rgb, a]) * 255).astype('uint8')).save(os.path.join(XH, 'ui_joystick_ring_lit.png'))
print('cut', sum(len(r) for r in NAMES), 'icons and lit the ring', big.size)
