"""Closes the thin gaps a head's recolour mask has along UV seams: each shows as a
hairline of the texture's own colour through a chosen skin swatch.

Usage: python mask_close.py <regions.png>...
"""
import sys
import numpy as np
from PIL import Image, ImageFilter

SIZE = 5    # texels at 1024


for f in sys.argv[1:]:
    r, g, b = Image.open(f).convert("RGB").split()
    closed = r.filter(ImageFilter.MaxFilter(SIZE)).filter(ImageFilter.MinFilter(SIZE))
    skin = np.asarray(closed, float)
    # Hair and iris give way to the skin that closed over them.
    hair = np.minimum(np.asarray(g, float), 255 - skin)
    Image.merge("RGB", (closed, Image.fromarray(hair.astype('uint8')), b)).save(f)
    print("mask_close: %s" % f)
