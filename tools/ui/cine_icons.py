"""Icons for the cinematic skills (CinematicSkills.h), composed from the game's own painted weapons with light
drawn over them. Usage: python cine_icons.py <app/src/main/assets>   (writes icons/skills/<slug>.png, 128 px)"""
import math, os, sys
import cv2
import numpy as np

A = sys.argv[1]
S = 512
rng = np.random.default_rng(7)

def load(p): return cv2.imread(os.path.join(A, p), cv2.IMREAD_UNCHANGED).astype(np.float32) / 255

def item(name, gain=1.35):
    im = load("ui/icons/%s.png" % name)
    im[..., :3] = np.clip(im[..., :3] * gain, 0, 1)
    ys, xs = np.where(im[..., 3] > .1)
    return im[ys.min():ys.max() + 1, xs.min():xs.max() + 1]

def lion():
    """The lion shield out of its ranked icon: the rank ring and pips painted out, the dark ground cut away."""
    im = cv2.imread(os.path.join(A, "icons/skills/recruit_defender.png"))[..., :3]
    m = np.zeros(im.shape[:2], np.uint8)
    cv2.circle(m, (64, 64), 57, 255, 9)
    cv2.circle(m, (64, 112), 7, 255, -1)
    im = cv2.inpaint(im, m, 4, cv2.INPAINT_TELEA)
    im = cv2.resize(im, (512, 512), interpolation=cv2.INTER_CUBIC)
    a = np.zeros((512, 512), np.uint8)
    half = np.array([(256, 34), (340, 66), (440, 78), (438, 250), (410, 350), (350, 430), (256, 486)])
    pts = np.concatenate([half, [(512 - x, y) for x, y in half[::-1]]]).astype(np.int32)
    cv2.fillPoly(a, [pts], 255, cv2.LINE_AA)
    return np.dstack([im.astype(np.float32) / 255 * 1.12, cv2.GaussianBlur(a, (0, 0), 1.5).astype(np.float32) / 255]).clip(0, 1)

class Icon:
    def __init__(self, tint):
        y, x = np.mgrid[0:S, 0:S].astype(np.float32)
        d = np.hypot(x - S / 2, y - S / 2) / (S / 2)
        t = np.array(tint[::-1], np.float32) / 255
        self.c = (np.array([30, 25, 22], np.float32) / 255 + t * .20 * np.clip(1 - d, 0, 1)[..., None]) * np.clip(1.12 - .45 * d, .4, 1)[..., None]
        self.t = t
    def put(self, im, cx, cy, size, deg=0, alpha=1.0, light=1.0):
        h, w = im.shape[:2]; k = size / max(h, w)
        M = cv2.getRotationMatrix2D((w / 2, h / 2), -deg, k); M[0, 2] += cx - w / 2; M[1, 2] += cy - h / 2
        pre = im.copy(); pre[..., :3] *= im[..., 3:]
        o = cv2.warpAffine(pre, M, (S, S), flags=cv2.INTER_AREA if k < 1 else cv2.INTER_CUBIC).clip(0, 1)
        a = o[..., 3:] * alpha
        sh = cv2.GaussianBlur(a, (0, 0), 9)[..., None]
        self.c = self.c * (1 - .55 * sh)
        self.c = self.c * (1 - a) + o[..., :3] * alpha * light
    def stroke(self, pts, width, power=1.0, white=.75, taper=(0.0, 0.0)):
        """A brushed streak of light along pts, thickest in the middle of its taper, with a glow."""
        m = np.zeros((S, S), np.uint8); n = len(pts)
        for i in range(n - 1):
            u = i / max(1, n - 2)
            w = width * (taper[0] + (1 - taper[0]) * min(1, u / .6)) * (taper[1] + (1 - taper[1]) * min(1, (1 - u) / .4))
            cv2.line(m, tuple(int(v * 16) for v in pts[i]), tuple(int(v * 16) for v in pts[i + 1]), 255, max(1, int(round(w))), cv2.LINE_AA, 4)
        m = m.astype(np.float32) / 255
        glow = cv2.GaussianBlur(m, (0, 0), max(4, width * .9)); soft = cv2.GaussianBlur(m, (0, 0), 1.6); core = cv2.GaussianBlur(cv2.erode(m, np.ones((3, 3))), (0, 0), max(1.5, width * .16))
        self.c += power * (glow[..., None] * self.t * .85 + soft[..., None] * self.t * .75 + core[..., None] * white * .6)
    def arc(self, cx, cy, rx, ry, a0, a1, width, rot=0, **k):
        t = np.radians(np.linspace(a0, a1, 90)); r = math.radians(rot)
        x, y = rx * np.cos(t), ry * np.sin(t)
        self.stroke(list(zip(cx + x * math.cos(r) - y * math.sin(r), cy + x * math.sin(r) + y * math.cos(r))), width, **k)
    def line(self, x0, y0, x1, y1, width, **k):
        self.stroke([(x0 + (x1 - x0) * u, y0 + (y1 - y0) * u) for u in np.linspace(0, 1, 40)], width, **k)
    def burst(self, cx, cy, r, power=1.0):
        y, x = np.mgrid[0:S, 0:S].astype(np.float32); d = np.hypot(x - cx, y - cy) / r
        g = np.exp(-d * d * 3)[..., None]; self.c += power * (g * self.t + (np.exp(-d * d * 18)[..., None]) * .8)
    def sparks(self, n, cx, cy, r0, r1):
        for _ in range(n):
            a = rng.uniform(0, 2 * math.pi); r = rng.uniform(r0, r1); l = rng.uniform(6, 20)
            x, y = cx + r * math.cos(a), cy + r * math.sin(a)
            self.line(x, y, x + l * math.cos(a), y + l * math.sin(a), rng.uniform(2, 5), power=.8)
    def crack(self, x, y, deg, length, width, power=1.0):
        p = [(x, y)]; a = math.radians(deg); n = 9
        for i in range(n):
            b = a + rng.uniform(-.55, .55); p.append((p[-1][0] + length / n * math.cos(b), p[-1][1] + length / n * math.sin(b)))
        q = []
        for (x0, y0), (x1, y1) in zip(p, p[1:]): q += [(x0 + (x1 - x0) * u, y0 + (y1 - y0) * u) for u in np.linspace(0, 1, 6)]
        self.stroke(q, width, power=power, taper=(1, .1))
    def save(self, name):
        c = 1 - np.exp(-np.clip(self.c, 0, None) * 1.35) ; c = np.clip(c * 1.16, 0, 1)
        cv2.imwrite(os.path.join(A, "icons/skills", name + ".png"), (cv2.resize(c, (128, 128), interpolation=cv2.INTER_AREA) * 255).astype(np.uint8))

def arrow():
    """An arrow pointing up."""
    im = np.zeros((420, 80, 4), np.uint8)
    cv2.line(im, (40, 70), (40, 400), (70, 110, 150, 255), 11, cv2.LINE_AA); cv2.line(im, (37, 70), (37, 400), (120, 165, 205, 255), 3, cv2.LINE_AA)
    cv2.fillPoly(im, [np.array([(40, 2), (64, 84), (40, 68)])], (190, 196, 205, 255), cv2.LINE_AA)
    cv2.fillPoly(im, [np.array([(40, 2), (16, 84), (40, 68)])], (235, 240, 246, 255), cv2.LINE_AA)
    for s, col in ((1, (150, 160, 172, 255)), (-1, (205, 212, 222, 255))):
        cv2.fillPoly(im, [np.array([(40, 318), (40 + s * 27, 348), (40 + s * 27, 416), (40, 390)])], col, cv2.LINE_AA)
    return im.astype(np.float32) / 255

STEEL, EMBER, GREEN, GOLD = (120, 190, 255), (255, 120, 40), (150, 235, 110), (255, 196, 84)
sword, axe, hammer, shield, arr = item("longsword", 1.5), item("dane_axe", 1.5), item("great_hammer", 1.4), lion(), arrow()
# (the sword and axe lie along the diagonal, point up and right: -45 stands them up)

i = Icon(STEEL); i.arc(330, 330, 250, 250, 120, 285, 34, taper=(.05, .5)); i.arc(350, 340, 215, 225, 135, 270, 12, power=.7, taper=(.05, .3)); i.put(sword, 285, 258, 345, -40); i.sparks(9, 230, 190, 60, 190); i.save("rising_slash")
i = Icon(STEEL); i.arc(256, 270, 215, 88, 185, 355, 14, rot=-14, power=.7, taper=(.1, .3)); i.put(sword, 256, 256, 380, 25); i.arc(256, 262, 222, 96, 10, 200, 30, rot=-14, taper=(.05, .4)); i.arc(256, 250, 160, 58, 0, 185, 13, rot=-14, power=.8, taper=(.1, .3)); i.save("whirlwind")
i = Icon(STEEL)
for k, d in enumerate((-64, 64, -32, 32, 0)):
    a = math.radians(d - 90); i.line(256 + 60 * math.cos(a), 440 + 60 * math.sin(a), 256 + 400 * math.cos(a), 440 + 400 * math.sin(a), 16, power=.45, taper=(.1, .2)); i.put(sword, 256 + 190 * math.cos(a), 420 + 190 * math.sin(a), 265, d - 45, light=1.1)
i.burst(256, 440, 110, .8); i.save("blade_storm")
i = Icon((150, 170, 255)); i.arc(262, 250, 190, 190, 60, 300, 62, taper=(0, 0), white=1.0); i.arc(262, 250, 204, 204, 70, 290, 16, power=.8, taper=(.1, .1)); i.put(sword, 270, 262, 430, 0, light=1.15); i.line(70, 446, 450, 70, 7, power=.9, taper=(.1, .1)); i.sparks(10, 262, 250, 120, 230); i.save("severing_moon")

i = Icon(EMBER); i.put(axe, 268, 180, 360, 112)
for d, l in ((18, 190), (162, 190), (60, 120), (118, 125), (90, 110)): i.crack(262, 352, d, l, 15)
i.burst(262, 350, 130, 1.0); i.sparks(12, 262, 340, 60, 190); i.save("earthsplitter")
i = Icon(EMBER); i.arc(256, 256, 218, 218, 200, 330, 24, power=.8, taper=(.05, .4)); i.arc(256, 256, 218, 218, 320, 450, 24, power=.8, taper=(.05, .4)); i.arc(256, 256, 218, 218, 80, 210, 24, power=.8, taper=(.05, .4)); i.put(axe, 256, 256, 390, 0); i.arc(256, 256, 150, 150, 250, 400, 11, power=.7, taper=(.05, .4)); i.arc(256, 256, 150, 150, 70, 220, 11, power=.7, taper=(.05, .4)); i.save("cyclone")
i = Icon(EMBER)
for o, w in ((0, 60), (-58, 24), (58, 24)): i.line(470 + o * .4, 20 + o * .4, 235 + o, 268 + o, w, power=.8, taper=(.1, .7), white=.5)
i.burst(190, 330, 150, 1.0); i.put(hammer, 250, 262, 330, 225, light=1.15); i.sparks(16, 180, 340, 70, 190); i.save("meteor_drop")
i = Icon(EMBER)
for r, p in ((225, .5), (160, .75), (95, 1.0)): i.arc(256, 350, r, r * .42, 0, 360, 13, power=p, taper=(1, 1))
for d in (10, 55, 125, 170): i.crack(256, 350, d, 200, 13, .9)
i.burst(256, 345, 170, 1.0); i.put(hammer, 256, 200, 370, 180, light=1.15); i.save("worldbreaker")

i = Icon(GREEN)
for x, y, s in ((110, 180, 220), (405, 165, 220), (190, 265, 270), (330, 255, 270), (258, 330, 300)):
    i.line(x + 34, y - 190, x + 8, y - 40, 15, power=.6, taper=(.05, .8)); i.put(arr, x, y, s, 188)
i.save("arrow_rain")
i = Icon(GREEN); i.arc(256, 500, 190, 190, 205, 335, 15, power=.8, taper=(.1, .1))
for d in (-34, 34, 0):
    a = math.radians(d - 90); i.line(256 + 20 * math.cos(a), 470 + 20 * math.sin(a), 256 + 300 * math.cos(a), 470 + 300 * math.sin(a), 18, power=.55, taper=(.1, .5)); i.put(arr, 256 + 255 * math.cos(a), 450 + 255 * math.sin(a), 310, d)
i.burst(256, 460, 90, .8); i.save("vault_shot")
i = Icon(GREEN)
for x, y, s in ((190, 90, 210), (345, 150, 240), (170, 215, 240), (330, 285, 270), (180, 350, 250), (345, 420, 220)):
    i.line(x - 190, y + 22, x - 20, y + 2, 13, power=.6, taper=(.05, .8)); i.put(arr, x, y, s, 83)
i.save("hail_of_arrows")
i = Icon((255, 214, 110))
for x, y, s in ((120, 330, 190), (392, 330, 190), (256, 390, 210)): i.line(256 + (x - 256) * .35, 150, x, y - 60, 14, power=.6, taper=(.2, .8)); i.put(arr, x, y, s, 180 + (256 - x) * .1)
i.burst(256, 140, 150, 1.1)
for d in range(0, 360, 45): a = math.radians(d - 90); l = 135 if d % 90 == 0 else 70; i.line(256, 140, 256 + l * math.cos(a), 140 + l * math.sin(a), 20, power=.8, taper=(1, .05))
i.save("starfall")

i = Icon(GOLD)
for r, p in ((235, .6), (165, .9)): i.arc(256, 420, r, r * .36, 180, 360, 16, power=p, taper=(.1, .1))
for d in (12, 168, 50, 130): i.crack(256, 425, d, 150, 12, .9)
i.burst(256, 430, 140, .9); i.put(shield, 256, 225, 350, 0, light=1.1); i.sparks(12, 256, 420, 90, 220); i.save("bulwark_slam")
i = Icon(GOLD); i.arc(250, 262, 226, 226, 115, 290, 28, taper=(.05, .5)); i.arc(262, 250, 226, 226, 300, 455, 15, power=.8, taper=(.05, .5)); i.put(shield, 262, 250, 345, 24, light=1.08); i.arc(256, 256, 190, 190, 150, 260, 9, power=.8, taper=(.05, .5)); i.save("shield_toss")
i = Icon(GOLD); i.burst(256, 256, 250, 1.0)
for d in range(0, 360, 30): a = math.radians(d + 8); i.line(256 + 120 * math.cos(a), 256 + 120 * math.sin(a), 256 + 250 * math.cos(a), 256 + 250 * math.sin(a), 17 if d % 60 == 0 else 9, power=.9, taper=(.4, .05))
i.put(shield, 256, 256, 310, 0, light=1.15); i.save("aegis_break")
i = Icon(GOLD); i.arc(256, 300, 235, 235, 200, 340, 20, power=.9, taper=(.1, .1)); i.put(shield, 125, 275, 270, -8, light=.8); i.put(shield, 387, 275, 270, 8, light=.8); i.burst(256, 270, 190, .6); i.put(shield, 256, 270, 350, 0, light=1.15); i.line(60, 470, 452, 470, 12, power=.8, taper=(.05, .05)); i.save("unbroken_rampart")
