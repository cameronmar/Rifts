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


if __name__ == "__main__":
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
