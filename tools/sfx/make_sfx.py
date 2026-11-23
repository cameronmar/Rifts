"""Synthesises the game's sound effects (original, no samples) into
app/src/main/res/raw/sfx_*.wav. Run from the repo root:  python tools/sfx/make_sfx.py

Every sound is built from noise, pitched sweeps and inharmonic partials:
whooshes are noise swept through a moving band, hits are a falling thud plus
a crack, metal is a set of decaying inharmonic partials (anvil, parry,
block), bells are partials at 1, 2.76, 5.4 (chimes), the quench is a
bubbling high hiss. Tune a sound by its function below and rerun."""
import os
import wave
import numpy as np

SR = 44100
OUT = os.path.join(os.path.dirname(__file__), "..", "..", "app", "src", "main", "res", "raw")
rng = np.random.default_rng(7)


def t(d):
    return np.arange(int(SR * d)) / SR


def env(d, attack=0.005, decay=0.2, curve=1.0):
    x = t(d)
    a = np.clip(x / max(attack, 1e-4), 0, 1)
    return a * np.exp(-np.maximum(0, x - attack) / decay) ** curve


def band(sig, lo, hi):
    """Band-pass by FFT mask with soft edges."""
    f = np.fft.rfftfreq(len(sig), 1 / SR)
    S = np.fft.rfft(sig)
    m = 1 / (1 + ((lo / np.maximum(f, 1)) ** 4)) * 1 / (1 + ((np.maximum(f, 1) / hi) ** 4))
    return np.fft.irfft(S * m, len(sig))


def sweep_noise(d, f0, f1, width=0.6, frame=0.012):
    """Noise through a band whose centre moves from f0 to f1 (overlap-add)."""
    n = int(SR * d)
    hop = int(SR * frame)
    win = np.hanning(hop * 2)
    out = np.zeros(n + hop * 2)
    noise = rng.standard_normal(n + hop * 2)
    for i in range(0, n, hop):
        k = i / n
        fc = f0 * (f1 / f0) ** k
        seg = band(noise[i:i + hop * 2] * win, fc * (1 - width / 2), fc * (1 + width / 2))
        out[i:i + hop * 2] += seg
    return out[:n]


def tone(d, f0, f1=None, shape="sine"):
    f1 = f1 or f0
    x = t(d)
    freq = f0 * (f1 / f0) ** (x / d)
    ph = 2 * np.pi * np.cumsum(freq) / SR
    if shape == "saw":
        return 2 * ((ph / (2 * np.pi)) % 1) - 1
    return np.sin(ph)


def partials(d, base, ratios, decays, amps):
    x = t(d)
    s = np.zeros_like(x)
    for r, dc, a in zip(ratios, decays, amps):
        s += a * np.sin(2 * np.pi * base * r * x + rng.random() * 6.28) * np.exp(-x / dc)
    return s


def pad(sig, d):
    n = int(SR * d)
    return np.pad(sig, (0, max(0, n - len(sig))))[:n]


def norm(sig, peak=0.9):
    sig = sig - np.mean(sig)
    m = np.max(np.abs(sig)) or 1
    fade = np.ones_like(sig)
    k = min(len(sig), int(SR * 0.01))
    fade[-k:] = np.linspace(1, 0, k)
    return sig / m * peak * fade


def write(name, sig, peak=0.9):
    os.makedirs(OUT, exist_ok=True)
    data = (norm(sig, peak) * 32767).astype(np.int16)
    with wave.open(os.path.join(OUT, f"sfx_{name}.wav"), "wb") as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR)
        w.writeframes(data.tobytes())
    print(f"sfx_{name}.wav  {len(data) / SR:.2f}s")


# --- Combat -----------------------------------------------------------------
def swing(heavy=False):
    d = 0.42 if heavy else 0.26
    s = sweep_noise(d, 380 if heavy else 700, 1500 if heavy else 2600, 0.7)
    e = np.sin(np.pi * np.clip(t(d) / d, 0, 1)) ** (1.6 if heavy else 2.2)
    return s * e


def hit(heavy=False):
    d = 0.32 if heavy else 0.2
    thud = tone(d, 120 if heavy else 150, 45 if heavy else 60) * env(d, 0.002, 0.09 if heavy else 0.06)
    body = band(rng.standard_normal(len(t(d))), 250, 1400) * env(d, 0.001, 0.05 if heavy else 0.035)
    crack = band(rng.standard_normal(len(t(d))), 2000, 6000) * env(d, 0.0005, 0.012)
    return thud * 1.0 + body * 0.55 + crack * (0.5 if heavy else 0.35)


def enemy_die():
    d = 0.75
    growl = band(tone(d, 150, 55, "saw") * (1 + 0.35 * np.sin(2 * np.pi * 22 * t(d))), 60, 900) * env(d, 0.02, 0.28)
    thump = tone(d, 90, 38) * env(d, 0.002, 0.12)
    dust = band(rng.standard_normal(len(t(d))), 300, 2500) * env(d, 0.05, 0.18) * 0.25
    return growl * 0.6 + thump + dust


def hurt():
    d = 0.24
    pulse = tone(d, 135, 105, "saw")
    voice = band(pulse, 500, 1500) * env(d, 0.01, 0.07)
    thud = tone(d, 110, 55) * env(d, 0.002, 0.05)
    return voice * 0.6 + thud


def metal(base, d, bright=1.0):
    ratios = [1.0, 2.32, 3.86, 5.41, 7.02, 8.9]
    decays = [d * 0.55, d * 0.4, d * 0.3, d * 0.22, d * 0.15, d * 0.1]
    amps = [1.0, 0.7, 0.55 * bright, 0.4 * bright, 0.3 * bright, 0.2 * bright]
    click = band(rng.standard_normal(len(t(d))), 3000, 9000) * env(d, 0.0003, 0.006)
    return partials(d, base, ratios, decays, amps) + click * 0.8


def block():
    return metal(420, 0.35, 0.7) + pad(tone(0.1, 160, 90) * env(0.1, 0.001, 0.03), 0.35) * 0.6


def parry():
    return metal(620, 0.6, 1.2)


def dodge():
    d = 0.2
    return sweep_noise(d, 900, 2400, 0.8) * np.sin(np.pi * t(d) / d) ** 2


def spell():
    d = 0.6
    x = t(d)
    s = np.zeros_like(x)
    for f, a in [(660, 1.0), (990, 0.6), (1320, 0.4), (1980, 0.25)]:
        s += a * np.sin(2 * np.pi * f * (1 + 0.25 * x / d) * x + 0.003 * np.sin(2 * np.pi * 6 * x) * f)
    sparkle = band(rng.standard_normal(len(x)), 4000, 11000) * (rng.random(len(x)) > 0.985) * 3
    whoosh = sweep_noise(d, 500, 3000, 0.9) * 0.6
    e = env(d, 0.04, 0.22)
    return (s * 0.35 + sparkle * 0.3 + whoosh) * e


# --- The forge ---------------------------------------------------------------
def anvil(good=True):
    d = 1.1 if good else 0.5
    ring = metal(880 if good else 640, d, 1.3 if good else 0.6)
    knock = tone(0.12, 240, 120) * env(0.12, 0.001, 0.02)
    return ring + pad(knock, d) * (0.5 if good else 1.0)


def quench():
    d = 1.6
    x = t(d)
    hiss = band(rng.standard_normal(len(x)), 2500, 10000)
    bubbles = 0.6 + 0.4 * np.sign(np.sin(2 * np.pi * (14 + 10 * rng.random()) * x)) * (rng.random(len(x)) > 0.3)
    e = np.clip(x / 0.04, 0, 1) * np.exp(-x / 0.55)
    sizzle = band(rng.standard_normal(len(x)), 800, 2500) * np.exp(-x / 0.15) * 0.5
    return hiss * bubbles * e + sizzle


def steel_down():
    d = 0.4
    return metal(300, d, 0.5) * 0.6 + pad(tone(0.15, 140, 80) * env(0.15, 0.001, 0.04), d)


# --- Rewards and UI --------------------------------------------------------------
def bell(f, d=1.2):
    return partials(d, f, [1.0, 2.0, 2.76, 4.07, 5.4], [d * 0.5, d * 0.35, d * 0.25, d * 0.15, d * 0.1], [1, 0.5, 0.35, 0.2, 0.12])


def arpeggio(notes, gap, d):
    out = np.zeros(int(SR * (gap * len(notes) + d)))
    for i, f in enumerate(notes):
        b = bell(f, d)
        k = int(SR * gap * i)
        out[k:k + len(b)] += b * (0.8 + 0.2 * i / len(notes))
    return out


def quest():
    return arpeggio([523.25, 659.25, 783.99, 1046.5], 0.11, 1.0)


def level_up():
    s = arpeggio([392.0, 523.25, 659.25, 783.99, 1046.5, 1318.5], 0.08, 1.3)
    shimmer = sweep_noise(len(s) / SR, 3000, 9000, 0.5) * np.exp(-t(len(s) / SR) / 0.6) * 0.15
    return s + shimmer


def coin():
    return arpeggio([1568.0, 2093.0], 0.07, 0.45)


def tap():
    d = 0.05
    return band(rng.standard_normal(len(t(d))), 1500, 5000) * env(d, 0.0005, 0.008) + tone(d, 900, 600) * env(d, 0.0005, 0.01) * 0.5


# --- Ambience (seamless loops, 22 kHz) --------------------------------------------
def loop_fade(sig, sr, xf=1.0):
    """Crossfades the tail into the head so the loop has no seam."""
    k = int(sr * xf)
    head, tail = sig[:k], sig[-k:]
    ramp = np.linspace(0, 1, k)
    out = sig[k:].copy()
    out[-k:] = tail * (1 - ramp) + head * ramp
    return out


def wind(d=14.0, sr=22050):
    n = int(sr * d)
    x = np.arange(n) / sr
    noise = rng.standard_normal(n)
    f = np.fft.rfftfreq(n, 1 / sr)
    S = np.fft.rfft(noise)
    S *= 1 / (1 + (f / 500) ** 2) * (f > 40)          # a soft, low roar
    base = np.fft.irfft(S, n)
    gust = 0.55 + 0.45 * np.sin(2 * np.pi * x / 7.0) * np.sin(2 * np.pi * x / 3.1 + 1.0)
    S2 = np.fft.rfft(rng.standard_normal(n)) * np.exp(-((f - 900) / 350) ** 2)   # a whistle on the gusts
    whistle = np.fft.irfft(S2, n) * np.clip(gust - 0.6, 0, 1) * 1.5
    return loop_fade(base * gust + whistle, sr)


def night(d=14.0, sr=22050):
    n = int(sr * d)
    x = np.arange(n) / sr
    air = wind(d, sr)[: n - int(sr * 1.0)] * 0.35
    crickets = np.zeros(n)
    for c in range(5):   # five crickets, each chirping in its own rhythm
        f0 = 4200 + 600 * c
        rate = 0.9 + 0.35 * c
        phase = rng.random()
        chirp = (np.sin(2 * np.pi * (x * rate + phase)) > 0.6).astype(float)
        trill = (np.sin(2 * np.pi * 32 * x) > 0).astype(float)
        crickets += np.sin(2 * np.pi * f0 * x) * chirp * trill * (0.25 + 0.15 * rng.random())
    crickets = loop_fade(crickets, sr)
    m = min(len(air), len(crickets))
    return air[:m] + crickets[:m] * 0.5


def write_sr(name, sig, sr, peak):
    os.makedirs(OUT, exist_ok=True)
    sig = sig - np.mean(sig)
    data = (sig / (np.max(np.abs(sig)) or 1) * peak * 32767).astype(np.int16)   # no end fade: it loops
    with wave.open(os.path.join(OUT, f"sfx_{name}.wav"), "wb") as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(sr)
        w.writeframes(data.tobytes())
    print(f"sfx_{name}.wav  {len(data) / sr:.2f}s")


# --- Footsteps (GAMEPLAY_UPGRADE_1 step 3): two takes per surface ---------------
SURFACE_SEED = {"stubble": 1, "grass": 2, "dirt": 3, "stone": 4, "wood": 5, "metal": 6}


def step(surface, take=0):
    r = np.random.default_rng(100 + take * 7 + SURFACE_SEED[surface])
    d = 0.16
    n = len(t(d))
    if surface == "stubble":     # dry cut stalks: a crunch of many small cracks
        crunch = band(r.standard_normal(n), 1800, 7000) * (r.random(n) > 0.82) * 1.4
        return crunch * env(d, 0.002, 0.045) + tone(d, 95, 60) * env(d, 0.001, 0.02) * 0.5
    if surface == "grass":       # soft: a brushed hiss and a muffled thump
        brush = band(r.standard_normal(n), 900, 4000) * env(d, 0.008, 0.04)
        return brush * 0.7 + tone(d, 80, 50) * env(d, 0.002, 0.03) * 0.7
    if surface == "dirt":        # a gritty scuff
        grit = band(r.standard_normal(n), 400, 3000) * env(d, 0.002, 0.03)
        return grit + tone(d, 110, 55) * env(d, 0.001, 0.025) * 0.8
    if surface == "stone":       # a hard tap with a short ring
        tap_ = band(r.standard_normal(n), 1500, 6000) * env(d, 0.0005, 0.01)
        return tap_ + tone(d, 180, 120) * env(d, 0.0005, 0.03) * 0.6
    if surface == "wood":        # a hollow knock
        return partials(d, 210 + 15 * take, [1.0, 2.1, 3.3], [0.05, 0.03, 0.015], [1.0, 0.5, 0.25]) + \
            band(r.standard_normal(n), 800, 3000) * env(d, 0.0005, 0.008) * 0.5
    # metal: a grating ring under the boot
    return metal(260 + 40 * take, d * 1.6, 0.6)[:n] * 0.7 + band(r.standard_normal(n), 2000, 8000) * env(d, 0.0005, 0.006)


# --- Weapons by class ------------------------------------------------------------
def swing_class(kind):
    if kind == "light":          # a dagger: a thin fast flick
        d = 0.16
        return sweep_noise(d, 1600, 4200, 0.6) * np.sin(np.pi * np.clip(t(d) / d, 0, 1)) ** 2.6
    if kind == "blunt":          # a mace or hammer: a low heavy whum
        d = 0.42
        s = sweep_noise(d, 220, 700, 0.8) + tone(d, 70, 110) * 0.4
        return s * np.sin(np.pi * np.clip(t(d) / d, 0, 1)) ** 1.5
    # axe: a chopping rush
    d = 0.34
    return sweep_noise(d, 330, 1300, 0.75) * np.sin(np.pi * np.clip(t(d) / d, 0, 1)) ** 1.7


def impact(kind):
    if kind == "blunt":          # a dull crunch
        d = 0.34
        thud = tone(d, 95, 38) * env(d, 0.002, 0.11)
        crunch = band(rng.standard_normal(len(t(d))), 300, 2200) * env(d, 0.001, 0.05)
        return thud * 1.2 + crunch * 0.7
    if kind == "axe":            # a chop into something solid
        d = 0.28
        chop = band(rng.standard_normal(len(t(d))), 600, 4000) * env(d, 0.0008, 0.03)
        thud = tone(d, 130, 55) * env(d, 0.001, 0.07)
        return chop * 0.9 + thud
    d = 0.22                     # a blade biting: a sharp slice over the hit
    slice_ = band(rng.standard_normal(len(t(d))), 2500, 9000) * env(d, 0.0005, 0.02)
    return slice_ * 0.8 + pad(hit(), d) * 0.6


def clang():                     # metal on metal: a blocked blade
    return metal(540, 0.5, 1.4) + metal(810, 0.5, 1.0) * 0.5


def bow_release():
    d = 0.3
    twang = partials(d, 110, [1, 2, 3, 4.1], [0.12, 0.08, 0.05, 0.03], [1, 0.5, 0.3, 0.15])
    whiz = sweep_noise(d, 2500, 900, 0.5) * env(d, 0.01, 0.1) * 0.5
    return twang + whiz


def carbine_shot(charged=False):
    d = 0.9 if charged else 0.55
    crack = band(rng.standard_normal(len(t(d))), 900, 8000) * env(d, 0.0003, 0.02)
    boom = tone(d, 90, 40) * env(d, 0.001, 0.12)
    tail = band(rng.standard_normal(len(t(d))), 200, 1200) * env(d, 0.01, 0.25) * 0.35
    s = crack * 1.2 + boom + tail
    if charged:                  # the ward jacket's whine and a bright ring of mana
        s += np.sin(2 * np.pi * (1800 + 900 * t(d)) * t(d)) * env(d, 0.005, 0.18) * 0.35 + \
            partials(d, 660, [1, 2.76, 5.4], [0.3, 0.2, 0.1], [0.4, 0.25, 0.15])
    return s


# --- Things you use ----------------------------------------------------------------
def creak(d=0.7, f0=180, f1=260):
    x = t(d)
    pulses = (np.sin(2 * np.pi * (35 + 25 * x / d) * x) > 0.7).astype(float)
    body = band(tone(d, f0, f1, "saw") * pulses, 300, 2500)
    return body * env(d, 0.05, 0.3)


def chest_open():
    return creak(0.6, 160, 230) + pad(tone(0.15, 200, 120) * env(0.15, 0.001, 0.04), 0.6) * 0.6


def door():
    return creak(0.9, 120, 180) * 1.2


def gate():                      # a farm gate: chain rattle and a swinging creak
    d = 0.8
    rattle = band(rng.standard_normal(len(t(d))), 2500, 8000) * (rng.random(len(t(d))) > 0.93) * env(d, 0.002, 0.2) * 2
    return creak(d, 220, 300) * 0.8 + rattle


def pick_rock():
    return metal(980, 0.25, 1.4) * 0.6 + band(rng.standard_normal(len(t(0.25))), 1000, 5000) * env(0.25, 0.0005, 0.03)


def harvest():
    d = 0.35
    return band(rng.standard_normal(len(t(d))), 1500, 6000) * env(d, 0.005, 0.08) + \
        sweep_noise(d, 1200, 3000, 0.6) * np.sin(np.pi * t(d) / d) ** 2 * 0.5


def blip():                      # a soft dialogue blip
    d = 0.07
    return tone(d, 740, 700) * env(d, 0.003, 0.025)


def pickup():
    return arpeggio([880.0, 1318.5], 0.05, 0.3) * 0.8


def menu(opening=True):
    d = 0.18
    return sweep_noise(d, 600 if opening else 2200, 2200 if opening else 600, 0.5) * np.sin(np.pi * t(d) / d) ** 2 * 0.7 + \
        tone(d, 520 if opening else 660, 660 if opening else 520) * env(d, 0.005, 0.06) * 0.4


def error():
    d = 0.22
    return (tone(d, 220, 210, "saw") * 0.5 + tone(d, 233, 225, "saw") * 0.5) * env(d, 0.005, 0.08) * \
        (np.sin(2 * np.pi * 18 * t(d)) > -0.2)


# --- Creatures ---------------------------------------------------------------------
def voice(d, f0, f1, formants, vib=0.0, rough=0.0):
    """A saw voice through formant bands: animal calls."""
    x = t(d)
    f = f0 * (f1 / f0) ** (x / d) * (1 + vib * np.sin(2 * np.pi * 5.5 * x))
    ph = 2 * np.pi * np.cumsum(f) / SR
    src = 2 * ((ph / (2 * np.pi)) % 1) - 1
    if rough: src = src * (1 + rough * 0.5 * np.sin(2 * np.pi * 31 * x) * rng.standard_normal(len(x)))
    out = np.zeros_like(x)
    for fc, bw, a in formants:
        out += band(src, fc - bw / 2, fc + bw / 2) * a
    return out


def wolf_growl():
    d = 0.9
    return voice(d, 85, 70, [(400, 300, 1.0), (900, 400, 0.5)], rough=1.0) * env(d, 0.08, 0.5)


def wolf_howl():
    d = 2.4
    x = t(d)
    f = 330 + 140 * np.sin(np.pi * np.clip(x / d, 0, 1)) ** 0.7
    ph = 2 * np.pi * np.cumsum(f * (1 + 0.012 * np.sin(2 * np.pi * 5 * x))) / SR
    s = np.sin(ph) + 0.3 * np.sin(2 * ph) + 0.1 * np.sin(3 * ph)
    e = np.clip(x / 0.35, 0, 1) * np.clip((d - x) / 0.6, 0, 1)
    return s * e + band(rng.standard_normal(len(x)), 800, 3000) * e * 0.04


def wolf_yelp():
    d = 0.28
    return voice(d, 900, 520, [(1200, 800, 1.0), (2500, 900, 0.4)]) * env(d, 0.004, 0.08)


def dog_bark():
    d = 0.22
    return voice(d, 330, 260, [(700, 500, 1.0), (1600, 700, 0.6)], rough=0.6) * env(d, 0.004, 0.06)


def dogs_barking():              # the farm dogs going spare, at a distance
    out = np.zeros(int(SR * 2.4))
    for at, g in [(0.0, 1.0), (0.3, 0.8), (0.62, 0.95), (1.25, 0.7), (1.5, 0.85), (1.9, 0.6)]:
        b = dog_bark() * g * (0.9 + 0.2 * rng.random())
        k = int(SR * at)
        out[k:k + len(b)] += b[:len(out) - k]
    return band(out, 200, 3500)


def kobold_chatter():
    out = np.zeros(int(SR * 0.8))
    for i in range(7):
        f = 700 + 500 * rng.random()
        b = voice(0.06, f, f * (0.8 + 0.5 * rng.random()), [(1800, 1400, 1.0), (3200, 1200, 0.5)]) * env(0.06, 0.003, 0.02)
        k = int(SR * (0.02 + i * 0.1 + 0.03 * rng.random()))
        out[k:k + len(b)] += b[:len(out) - k]
    return out


def lizard_hiss():
    d = 0.8
    return band(rng.standard_normal(len(t(d))), 2500, 9000) * env(d, 0.06, 0.35) + \
        band(rng.standard_normal(len(t(d))), 500, 1500) * env(d, 0.02, 0.1) * 0.3


def orc_grunt():
    d = 0.45
    return voice(d, 105, 80, [(450, 300, 1.0), (1100, 400, 0.4)], rough=0.8) * env(d, 0.01, 0.15)


def beast_roar():
    d = 2.0
    lo = voice(d, 70, 52, [(300, 400, 1.0), (800, 500, 0.6), (1600, 800, 0.25)], vib=0.02, rough=1.2)
    breath = band(rng.standard_normal(len(t(d))), 300, 4000) * 0.35
    return (lo + breath) * env(d, 0.15, 0.8)


# --- The prologue --------------------------------------------------------------------
def header_engine(d=4.0, sr=22050):
    """The header's diesel: firing pulses, a low drone, the reel's rattle (a loop)."""
    n = int(sr * d)
    x = np.arange(n) / sr
    fire = 26.0
    pulses = np.maximum(0, np.sin(2 * np.pi * fire * x)) ** 6
    drone = np.sin(2 * np.pi * fire * 2 * x) * 0.5 + np.sin(2 * np.pi * fire * 3 * x + 1) * 0.25
    rr = np.random.default_rng(11)
    f = np.fft.rfftfreq(n, 1 / sr)
    rumble = np.fft.irfft(np.fft.rfft(rr.standard_normal(n)) * (1 / (1 + (f / 220) ** 3)), n)
    rattle = rr.standard_normal(n) * (np.sin(2 * np.pi * 7.5 * x) > 0.85) * 0.15
    s = pulses * 0.7 + drone * 0.4 + rumble / (np.max(np.abs(rumble)) or 1) * 0.5 + rattle
    return loop_fade(s, sr, 0.5)


def grain_chute(d=6.0, sr=22050):
    """Grain pouring down a chute: dense granular hiss (a loop)."""
    n = int(sr * d)
    rr = np.random.default_rng(12)
    grains = rr.standard_normal(n) * (rr.random(n) > 0.6)
    f = np.fft.rfftfreq(n, 1 / sr)
    s = np.fft.irfft(np.fft.rfft(grains) * np.exp(-((f - 2600) / 1800) ** 2), n)
    x = np.arange(n) / sr
    s = s * (0.85 + 0.15 * np.sin(2 * np.pi * x / 1.7))
    return loop_fade(s, sr, 0.5)


def fire_crackle(d=6.0, sr=22050):
    """A camp fire: a low breath and random pops (a loop)."""
    n = int(sr * d)
    rr = np.random.default_rng(13)
    f = np.fft.rfftfreq(n, 1 / sr)
    breath = np.fft.irfft(np.fft.rfft(rr.standard_normal(n)) * (1 / (1 + (f / 400) ** 2)), n)
    breath /= np.max(np.abs(breath)) or 1
    pops = np.zeros(n)
    for _ in range(int(d * 9)):
        k = rr.integers(0, n - 800)
        L = rr.integers(60, 600)
        pops[k:k + L] += rr.standard_normal(L) * np.exp(-np.arange(L) / (L / 4)) * rr.uniform(0.3, 1.0)
    return loop_fade(breath * 0.35 + pops, sr, 0.4)


def rift(opening=True):
    d = 2.6 if opening else 2.0
    x = t(d)
    sweep = sweep_noise(d, 120 if opening else 1800, 1800 if opening else 120, 0.9)
    tonal = np.zeros_like(x)
    for f, a in [(55, 1.0), (82.5, 0.6), (110, 0.5)]:
        tonal += a * np.sin(2 * np.pi * f * (1 + (0.5 if opening else -0.3) * x / d) * x)
    shimmer = band(rng.standard_normal(len(x)), 5000, 11000) * (rng.random(len(x)) > 0.97) * 2
    e = np.clip(x / (0.6 if opening else 0.05), 0, 1) * np.clip((d - x) / 0.5, 0, 1)
    return (sweep + tonal * 0.6 + shimmer * 0.3) * e


def insects(d=10.0, sr=22050):
    """Night insects alone (a loop), laid over the zone's wind."""
    n = int(sr * d)
    x = np.arange(n) / sr
    rr = np.random.default_rng(14)
    s = np.zeros(n)
    for c in range(7):
        f0 = 3800 + 450 * c
        rate = 0.7 + 0.3 * c
        chirp = (np.sin(2 * np.pi * (x * rate + rr.random())) > 0.55).astype(float)
        trill = (np.sin(2 * np.pi * (28 + 4 * c) * x) > 0).astype(float)
        s += np.sin(2 * np.pi * f0 * x) * chirp * trill * (0.2 + 0.15 * rr.random())
    return loop_fade(s, sr)


def extras():
    """Everything GAMEPLAY_UPGRADE_1 step 3 added (python make_sfx.py extras)."""
    for surf in SURFACE_SEED:
        for k in range(2):
            write(f"step_{surf}{k}", step(surf, k), 0.5)
    for kind in ("light", "blunt", "axe"):
        write(f"swing_{kind}", swing_class(kind), 0.7)
    for kind in ("blade", "blunt", "axe"):
        write(f"impact_{kind}", impact(kind), 0.9)
    write("clang", clang(), 0.8)
    write("bow_release", bow_release(), 0.7)
    write("carbine", carbine_shot(), 0.95)
    write("carbine_charged", carbine_shot(True), 0.95)
    write("chest_open", chest_open(), 0.7)
    write("door", door(), 0.7)
    write("gate", gate(), 0.7)
    write("pick_rock", pick_rock(), 0.75)
    write("harvest", harvest(), 0.6)
    write("blip", blip(), 0.4)
    write("pickup", pickup(), 0.6)
    write("menu_open", menu(True), 0.5)
    write("menu_close", menu(False), 0.5)
    write("error", error(), 0.5)
    write("wolf_growl", wolf_growl(), 0.8)
    write("wolf_howl", wolf_howl(), 0.7)
    write("wolf_yelp", wolf_yelp(), 0.75)
    write("dogs_bark", dogs_barking(), 0.7)
    write("kobold", kobold_chatter(), 0.7)
    write("lizard_hiss", lizard_hiss(), 0.7)
    write("orc_grunt", orc_grunt(), 0.8)
    write("beast_roar", beast_roar(), 0.9)
    write("rift_open", rift(True), 0.9)
    write("rift_close", rift(False), 0.9)
    write_sr("loop_engine", header_engine(), 22050, 0.6)
    write_sr("loop_chute", grain_chute(), 22050, 0.6)
    write_sr("loop_fire", fire_crackle(), 22050, 0.6)
    write_sr("amb_insects", insects(), 22050, 0.5)


# --- Dialogue standing (docs/story/DIALOGUE_AND_STANDING.md) ---------------------
def crumble():
    """A soulless creature going to ash: a dry rushing collapse, a scatter of brittle ticks."""
    d = 1.1
    rush = sweep_noise(d, 2200, 500, 0.8) * env(d, 0.03, 0.45, 1.4)
    grit = np.zeros(len(t(d)))
    for _ in range(38):   # fragments landing
        k = int(rng.uniform(0.02, 0.8) * SR)
        n = int(0.006 * SR)
        click = band(rng.standard_normal(n * 4), 2500, 7000)[:n] * np.exp(-np.arange(n) / (0.0015 * SR))
        grit[k:k + n] += click * rng.uniform(0.2, 0.7)
    sigh = tone(d, 140, 70) * env(d, 0.01, 0.25) * 0.3
    return rush + grit * 0.8 + sigh


def approve():
    """An NPC approves: two soft rising bell notes."""
    return arpeggio([659.25, 987.77], 0.09, 0.6) * 0.7


def disapprove():
    """An NPC disapproves: two low falling notes, muted."""
    s = arpeggio([392.0, 311.13], 0.11, 0.55)
    return band(s, 120, 1800) * 0.8


def interrupt_prompt():
    """An interrupt flashes up: a quick bright swell, then a ringing tick."""
    d = 0.5
    swell = sweep_noise(d, 900, 4200, 0.4) * env(d, 0.12, 0.12) * 0.5
    b = bell(1760.0, 0.35)
    swell[:len(b)] += b[:len(swell)] * 0.6
    return swell


def collar_hum():
    """A collar's rune humming: a beating pair of tones with a slow wobble (a loop)."""
    d = 3.0
    x = t(d)
    wob = 1.0 + 0.004 * np.sin(2 * np.pi * 0.7 * x)
    sig = np.sin(2 * np.pi * 220.0 * x * wob) + 0.6 * np.sin(2 * np.pi * 223.5 * x) + 0.25 * np.sin(2 * np.pi * 661.0 * x)
    return loop_fade(sig * 0.5, SR, 0.5)


def collar_crack():
    """The collar breaks: a rising whine, then a crack like ice on a trough."""
    d = 1.4
    whine = tone(0.7, 600, 2400) * env(0.7, 0.6, 0.05) * 0.4
    crack_d = 0.7
    crack = band(rng.standard_normal(len(t(crack_d))), 1200, 9000) * env(crack_d, 0.001, 0.06)
    ring = metal(1900, crack_d, 1.3) * 0.5
    out = np.zeros(len(t(d)))
    out[:len(whine)] += whine
    k = len(whine) - int(0.02 * SR)
    tail = crack + ring[:len(crack)]
    out[k:k + len(tail)] += tail[:len(out) - k]
    return out


def standing():
    """Everything DIALOGUE_AND_STANDING added (python make_sfx.py standing)."""
    write("crumble", crumble(), 0.75)
    write("approve", approve(), 0.45)
    write("disapprove", disapprove(), 0.45)
    write("interrupt", interrupt_prompt(), 0.6)
    write("collar_hum", collar_hum(), 0.5)
    write("collar_crack", collar_crack(), 0.9)


if __name__ == "__main__" and len(__import__("sys").argv) > 1 and __import__("sys").argv[1] == "extras":
    extras()
elif __name__ == "__main__" and len(__import__("sys").argv) > 1 and __import__("sys").argv[1] == "standing":
    standing()
elif __name__ == "__main__":
    write("swing", swing(), 0.7)
    write("swing_heavy", swing(True), 0.8)
    write("hit", hit(), 0.85)
    write("hit_heavy", hit(True), 0.95)
    write("enemy_die", enemy_die(), 0.85)
    write("hurt", hurt(), 0.8)
    write("block", block(), 0.75)
    write("parry", parry(), 0.8)
    write("dodge", dodge(), 0.6)
    write("spell", spell(), 0.7)
    write("anvil", anvil(True), 0.9)
    write("anvil_dull", anvil(False), 0.7)
    write("quench", quench(), 0.7)
    write("steel_down", steel_down(), 0.7)
    write("quest", quest(), 0.7)
    write("level_up", level_up(), 0.75)
    write("coin", coin(), 0.6)
    write("tap", tap(), 0.5)
    write_sr("amb_wind", wind(), 22050, 0.6)
    write_sr("amb_night", night(), 22050, 0.6)
