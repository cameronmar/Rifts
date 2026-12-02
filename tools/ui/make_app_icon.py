"""The app's icon: the HUD plate's lion medallion on dark steel (3D Assets/UI/kit_raw/hud_plate.png).
Usage: python make_app_icon.py [cx cy r]   (the medallion's centre and radius in the raw picture, as shares of its height)"""
import os, sys
import numpy as np
from PIL import Image, ImageFilter
H = os.path.dirname(os.path.abspath(__file__))
R = os.path.join(H, '..', '..')
RES = os.path.join(R, 'app', 'src', 'main', 'res')
cx, cy, r = (float(x) for x in sys.argv[1:4]) if len(sys.argv) > 3 else (0.371, 0.500, 0.224)
raw = Image.open(os.path.join(R, '3D Assets', 'UI', 'kit_raw', 'hud_plate.png')).convert('RGB')
W, h = raw.size
print('raw', raw.size)
cx, cy, r = cx * h, cy * h, r * h
med = raw.crop((int(cx - r), int(cy - r), int(cx + r), int(cy + r))).resize((264, 264), Image.LANCZOS).filter(ImageFilter.UnsharpMask(1.2, 60, 2))
yy, xx = np.mgrid[0:264, 0:264]
a = np.clip((131.0 - np.sqrt((xx - 131.5) ** 2 + (yy - 131.5) ** 2)) / 1.6, 0, 1)
# 108 dp at 4x: the middle 66 dp (264 px) is never cropped.
fore = Image.new('RGBA', (432, 432))
shadow = Image.new('L', (432, 432)); shadow.paste(Image.fromarray((a * 190).astype('uint8')), (84, 92)); shadow = shadow.filter(ImageFilter.GaussianBlur(9))
fore.paste((0, 0, 0, 255), (0, 0), shadow)
m = Image.fromarray(np.dstack([np.array(med), (a * 255).astype('uint8')]), 'RGBA')
fore.alpha_composite(m, (84, 84))
yy, xx = np.mgrid[0:432, 0:432]
d = np.sqrt((xx - 216) ** 2 + (yy - 190) ** 2) / 300
rng = np.random.default_rng(5)
brushed = np.array(Image.fromarray((rng.random((432, 432)) * 255).astype('uint8')).filter(ImageFilter.BoxBlur(1)).resize((432, 48)).resize((432, 432), Image.BICUBIC)).astype(float) / 255
base = np.clip(1 - d, 0, 1)[..., None] * np.array([34, 50, 78]) + np.array([13, 16, 23]) + (brushed[..., None] - 0.5) * 9
back = Image.fromarray(np.clip(base, 0, 255).astype('uint8'))
out = os.path.join(RES, 'drawable-nodpi')
fore.save(os.path.join(out, 'app_icon_fore.png')); back.save(os.path.join(out, 'app_icon_back.png'))
full = back.convert('RGBA'); full.alpha_composite(fore)
full = full.crop((72, 72, 360, 360))
full.convert('RGB').resize((512, 512), Image.LANCZOS).save(os.path.join(R, 'tools', 'ui', 'src', 'app_icon_512.png'))   # the store listing's
for dpi, n in (('mdpi', 48), ('hdpi', 72), ('xhdpi', 96), ('xxhdpi', 144), ('xxxhdpi', 192)):
    f = os.path.join(RES, 'mipmap-' + dpi)
    if not os.path.isdir(f): continue
    im = full.resize((n, n), Image.LANCZOS)
    im.save(os.path.join(f, 'ic_launcher.webp'), lossless=True)
    yy, xx = np.mgrid[0:n, 0:n]; c = np.clip((n / 2 - np.sqrt((xx - n / 2 + .5) ** 2 + (yy - n / 2 + .5) ** 2)), 0, 1)
    b = np.array(im); b[..., 3] = (b[..., 3] * c).astype('uint8')
    Image.fromarray(b).save(os.path.join(f, 'ic_launcher_round.webp'), lossless=True)
for f in ('ic_launcher.xml', 'ic_launcher_round.xml'):
    open(os.path.join(RES, 'mipmap-anydpi', f), 'w', newline='\n').write('''<?xml version="1.0" encoding="utf-8"?>
<!-- The lion medallion (tools/ui/make_app_icon.py). -->
<adaptive-icon xmlns:android="http://schemas.android.com/apk/res/android">
    <background android:drawable="@drawable/app_icon_back" />
    <foreground android:drawable="@drawable/app_icon_fore" />
</adaptive-icon>
''')
