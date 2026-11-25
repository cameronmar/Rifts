"""The game's music: composed here as scale degrees and rendered by a small
synth into app/src/main/res/raw/music_*.ogg (stereo Vorbis, seamless loops).
Original, no samples.  python tools/music/make_music.py [track ...]

Needs numpy and soundfile (pip install soundfile; its libsndfile writes Vorbis).

Tracks (Music.kt picks one by what's happening; the engine's cue is
Simulation::musicCue):
  title    the start screen and the creator: the main theme, D minor
  night    the prologue's farm at midnight: harp, flute, a held drone, uneasy
  steppe   the open steppe and the wilds: lute ostinato, fiddle-flute, wide strings
  camp     the Horizon Camp: warm, lute and flute, a light drum
  dungeon  silo seven and the dungeon halls: drones, deep pulses, far bells
  battle   a fight: taiko, driving low strings, horns on the theme
  boss     a captain or worse, or a story boss: choir chant, heavier drums

How it's written: each track is a tempo, a key and mode, a chord per bar
(scale degree of the root), and parts. Melodies are strings of
"degree:beats" ("5:1.5 4:0.5 b3:2 r:1"; ' raises an octave, , lowers one,
b/# alter). Every note is rendered by its instrument function, panned, and sent
to a hall reverb (convolution with a decaying stereo noise tail). The end of the
render (notes still ringing and the reverb tail) is folded back onto the start
so the loop has no seam.

Instruments: strings are four detuned anti-aliased saws through a low-pass
with delayed vibrato; the choir is saws through vowel formants; horns are a dark
and a bright saw layer (the bright one fades: the attack "blat"); the flute is a
sine with breath; harp and lute are additive plucks (high partials die first);
drums are pitch-dropping sines with skin noise, driven into saturation.
"""
import os
import sys
import numpy as np

SR = 32000
OUT = os.path.join(os.path.dirname(__file__), "..", "..", "app", "src", "main", "res", "raw")
MODES = {"aeolian": [0, 2, 3, 5, 7, 8, 10], "dorian": [0, 2, 3, 5, 7, 9, 10], "phrygian": [0, 1, 3, 5, 7, 8, 10],
         "ionian": [0, 2, 4, 5, 7, 9, 11], "mixolydian": [0, 2, 4, 5, 7, 9, 10]}


# --- Signal helpers ----------------------------------------------------------------
def tt(n):
    return np.arange(n) / SR


def hz(midi):
    return 440.0 * 2 ** ((midi - 69) / 12)


def lowpass(sig, fc, order=2):
    if fc >= SR / 2: return sig
    f = np.fft.rfftfreq(len(sig), 1 / SR)
    return np.fft.irfft(np.fft.rfft(sig) / np.sqrt(1 + (f / fc) ** (2 * order)), len(sig))


def bandpass(sig, lo, hi):
    f = np.fft.rfftfreq(len(sig), 1 / SR)
    m = 1 / np.sqrt(1 + (lo / np.maximum(f, 1)) ** 4) / np.sqrt(1 + (f / hi) ** 4)
    return np.fft.irfft(np.fft.rfft(sig) * m, len(sig))


def saw(freq, n, r):
    """An anti-aliased (polyBLEP) saw; freq is a number or an array."""
    dt = np.broadcast_to(np.asarray(freq, dtype=np.float64) / SR, (n,))
    ph = (r.random() + np.cumsum(dt)) % 1.0
    s = 2 * ph - 1
    a = ph < dt
    x = ph[a] / dt[a]
    s[a] -= x + x - x * x - 1
    b = ph > 1 - dt
    x = (ph[b] - 1) / dt[b]
    s[b] -= x * x + x + x + 1
    return s


def adsr(n, a, d, s, r_, held):
    """Attack, decay to sustain, held for `held` s from the start, then release."""
    x = tt(n)
    e = np.where(x < a, x / max(a, 1e-4), s + (1 - s) * np.exp(-(x - a) / max(d, 1e-4)))
    rel = np.clip(1 - (x - held) / max(r_, 1e-4), 0, 1)
    return e * np.where(x > held, rel ** 2, 1)


def vibrato(n, rate=5.2, depth=0.004, delay=0.35):
    x = tt(n)
    return 1 + depth * np.clip((x - delay) / 0.5, 0, 1) * np.sin(2 * np.pi * rate * x)


# --- Instruments: f(freq, dur, vel, r) -> mono note (length includes its release) ---
def strings(f, dur, vel, r, attack=0.35, release=0.7, bright=1.0):
    n = int(SR * (dur + release))
    vib = vibrato(n)
    s = sum(saw(f * 2 ** (c / 1200) * vib, n, r) for c in (-9, -3, 4, 10)) / 4
    s = lowpass(s, min(f * 5 * bright, 5000) * (0.6 + 0.4 * vel))
    return s * adsr(n, attack, 0.3, 0.85, release, dur) * vel


def spiccato(f, dur, vel, r):
    n = int(SR * (min(dur, 0.25) + 0.15))
    s = sum(saw(f * 2 ** (c / 1200), n, r) for c in (-7, 0, 6)) / 3
    s = lowpass(s, min(f * 7, 6000) * (0.5 + 0.5 * vel))
    x = tt(n)
    return s * np.clip(x / 0.004, 0, 1) * np.exp(-x / 0.09) * vel


VOWELS = {"ah": [(750, 1.0), (1150, 0.6), (2800, 0.25)], "oh": [(450, 1.0), (800, 0.55), (2830, 0.15)],
          "oo": [(320, 1.0), (760, 0.35), (2600, 0.08)]}


def choir(f, dur, vel, r, vowel="ah", attack=0.5):
    n = int(SR * (dur + 0.9))
    vib = vibrato(n, 5.0, 0.006, 0.2)
    src = sum(saw(f * 2 ** (c / 1200) * vib, n, r) for c in (-12, -4, 5, 13)) / 4
    out = np.zeros(n)
    for fc, a in VOWELS[vowel]:
        out += bandpass(src, fc * 0.82, fc * 1.18) * a
    breath = bandpass(r.standard_normal(n), 1500, 6000) * 0.04
    return (out + breath) * adsr(n, attack, 0.4, 0.9, 0.9, dur) * vel * 2.2


def horn(f, dur, vel, r):
    n = int(SR * (dur + 0.4))
    vib = vibrato(n, 4.8, 0.003, 0.4)
    src = (saw(f * vib, n, r) + saw(f * 1.003 * vib, n, r)) / 2
    dark = lowpass(src, f * 2.2, 3)
    bright = lowpass(src, f * 6, 2)
    x = tt(n)
    blat = np.exp(-x / 0.12) * vel
    s = dark + (bright - dark) * blat * 0.7
    return s * adsr(n, 0.06, 0.4, 0.8, 0.35, dur) * vel


def flute(f, dur, vel, r):
    n = int(SR * (dur + 0.25))
    vib = vibrato(n, 5.0, 0.005, 0.3)
    ph = 2 * np.pi * np.cumsum(f * vib) / SR
    s = np.sin(ph) + 0.18 * np.sin(2 * ph) + 0.06 * np.sin(3 * ph)
    breath = bandpass(r.standard_normal(n), f * 1.8, f * 2.6) * 0.035
    chiff = bandpass(r.standard_normal(n), 2000, 6000) * np.exp(-tt(n) / 0.015) * 0.06
    return (s + breath + chiff) * adsr(n, 0.05, 0.3, 0.85, 0.2, dur) * vel


def pluck(f, dur, vel, r, ring=2.2, bright=1.0, pos=0.18):
    """Harp and lute: additive partials, the high ones dying first."""
    length = min(ring * (220 / f) ** 0.3, 4.0) + 0.1
    n = int(SR * length)
    x = tt(n)
    s = np.zeros(n)
    for k in range(1, 16):
        fk = f * k * (1 + 0.0004 * k * k)
        if fk > SR * 0.45: break
        a = abs(np.sin(np.pi * k * pos)) / k ** (1.4 - 0.4 * bright)
        tau = length * 0.45 / (1 + 0.5 * (k - 1) / bright)
        s += a * np.sin(2 * np.pi * fk * x + r.random() * 6.28) * np.exp(-x / tau)
    return s * np.clip(x / 0.002, 0, 1) * vel


def harp(f, dur, vel, r):
    return pluck(f, dur, vel, r, 2.6, 0.9, 0.2)


def lute(f, dur, vel, r):
    s = pluck(f, dur, vel, r, 1.1, 1.3, 0.13)
    return s + bandpass(s, 180, 600) * 0.5   # the body's warmth


def bell(f, dur, vel, r):
    d = 3.5
    n = int(SR * d)
    x = tt(n)
    s = np.zeros(n)
    for ratio, tau, a in [(1, 1.6, 1), (2.0, 1.1, 0.45), (2.76, 0.9, 0.35), (5.4, 0.4, 0.2), (8.9, 0.2, 0.1)]:
        s += a * np.sin(2 * np.pi * f * ratio * x) * np.exp(-x / tau)
    return s * np.clip(x / 0.002, 0, 1) * vel


def drone(f, dur, vel, r):
    return strings(f, dur, vel, r, attack=2.5, release=2.5, bright=0.5)


def pad_lo(f, dur, vel, r):
    return strings(f, dur, vel, r, attack=0.8, release=1.2, bright=0.7)


def drop_sine(n, f0, f1, k):
    x = tt(n)
    f = f1 + (f0 - f1) * np.exp(-x * k)
    return np.sin(2 * np.pi * np.cumsum(f) / SR)


def taiko(f, dur, vel, r):
    n = int(SR * 1.2)
    x = tt(n)
    body = drop_sine(n, 130, 52, 14) * np.exp(-x / 0.38)
    skin = bandpass(r.standard_normal(n), 150, 1800) * np.exp(-x / 0.035)
    s = np.tanh((body + skin * 0.5) * 2.2)
    return s * vel


def frame_drum(f, dur, vel, r):
    n = int(SR * 0.5)
    x = tt(n)
    body = drop_sine(n, 210, 140, 20) * np.exp(-x / 0.14)
    skin = bandpass(r.standard_normal(n), 400, 3500) * np.exp(-x / 0.025)
    return (body + skin * 0.6) * vel


def snare(f, dur, vel, r):
    n = int(SR * 0.35)
    x = tt(n)
    rattle = bandpass(r.standard_normal(n), 1200, 8000) * np.exp(-x / 0.07)
    body = drop_sine(n, 260, 180, 30) * np.exp(-x / 0.04)
    return np.tanh((rattle * 0.8 + body * 0.6) * 1.5) * vel


def shaker(f, dur, vel, r):
    n = int(SR * 0.12)
    x = tt(n)
    return bandpass(r.standard_normal(n), 5000, 12000) * np.clip(x / 0.01, 0, 1) * np.exp(-x / 0.03) * vel


def boom(f, dur, vel, r):
    n = int(SR * 2.0)
    x = tt(n)
    s = drop_sine(n, 90, 30, 6) * np.exp(-x / 0.7)
    rumble = lowpass(r.standard_normal(n), 120) * np.exp(-x / 0.5) * 2
    return np.tanh((s + rumble) * 1.8) * vel


def swell(f, dur, vel, r):
    """A reversed cymbal: noise rising into the next downbeat."""
    n = int(SR * dur)
    x = tt(n)
    s = bandpass(r.standard_normal(n), 3000, 12000)
    return s * (x / dur) ** 3 * vel


# --- Notation -----------------------------------------------------------------------
class Key:
    """Degrees count from the tonic's MAJOR scale, as musicians write them: in
    any key '3' is the major third and 'b3' the minor (so a minor-key melody
    says b3 b6 b7). The mode decides each chord's quality: a root that belongs
    to the mode gets the mode's own triad; any other root is major unless it
    ends in 'm' (or 'M' to force major)."""
    MAJOR = [0, 2, 4, 5, 7, 9, 11]

    def __init__(self, tonic_midi, mode):
        self.tonic, self.steps = tonic_midi, MODES[mode]

    def degree(self, tok):
        """'5' '4,' "1'" 'b3' '#7' -> midi."""
        acc = 0
        while tok and tok[0] in "b#":
            acc += -1 if tok[0] == "b" else 1
            tok = tok[1:]
        octv = tok.count("'") - tok.count(",")
        d = int(tok.strip("',")) - 1
        return self.tonic + 12 * (octv + d // 7) + self.MAJOR[d % 7] + acc

    def chord(self, tok):
        force = None
        if tok[-1] in "Mm":
            force, tok = tok[-1], tok[:-1]
        root = self.degree(tok)
        pc = (root - self.tonic) % 12
        if force is None and pc in self.steps:
            i = self.steps.index(pc)
            return [root, root + (self.steps[(i + 2) % 7] - pc) % 12, root + (self.steps[(i + 4) % 7] - pc) % 12]
        return [root, root + (3 if force == "m" else 4), root + 7]


def melody(text):
    """'5:1.5 4:0.5 r:2' -> [(tok or None, beats)]."""
    out = []
    for item in text.split():
        if item == "|": continue
        tok, beats = item.split(":")
        out.append((None if tok == "r" else tok, float(beats)))
    return out


class Track:
    def __init__(self, name, bpm, key, bars, beats_per_bar=4, reverb=2.6, wet=0.32, seed=1, level=1.0):
        self.name, self.bpm, self.key = name, bpm, key
        self.level = level   # the track's loudness against the others (calm music sits lower)
        self.beat = 60.0 / bpm
        self.bar = self.beat * beats_per_bar
        self.bars = bars
        self.length = self.bar * bars
        self.tail = 6.0
        n = int(SR * (self.length + self.tail))
        self.dry = np.zeros((2, n))
        self.send = np.zeros((2, n))
        self.reverb, self.wet = reverb, wet
        self.r = np.random.default_rng(seed)
        self.count = 0

    def note(self, inst, at, midi, beats, vel=0.8, pan=0.0, rev=0.4, human=0.012):
        """Adds one note at `at` beats (absolute), `beats` long."""
        t0 = at * self.beat + (self.r.random() - 0.5) * human
        t0 = max(0.0, t0)
        s = inst(hz(midi), beats * self.beat, vel * (0.92 + 0.16 * self.r.random()), self.r)
        k = int(SR * t0)
        m = min(len(s), self.dry.shape[1] - k)
        if m <= 0: return
        gl, gr = np.sqrt((1 - pan) / 2), np.sqrt((1 + pan) / 2)
        self.dry[0, k:k + m] += s[:m] * gl
        self.dry[1, k:k + m] += s[:m] * gr
        self.send[0, k:k + m] += s[:m] * gl * rev
        self.send[1, k:k + m] += s[:m] * gr * rev
        self.count += 1

    def line(self, inst, bar0, text, octave=0, vel=0.8, pan=0.0, rev=0.4, legato=1.0):
        """A melody from `bar0`, in the track's key, octave-shifted."""
        at = bar0 * self.bar / self.beat
        for tok, beats in melody(text):
            if tok:
                self.note(inst, at, self.key.degree(tok) + 12 * octave, beats * legato, vel, pan, rev)
            at += beats

    def chords(self, inst, bar0, roots, octave=0, vel=0.5, pan=0.0, rev=0.5, spread=0.3, bars_each=1):
        """Held chords, one per bar (or `bars_each`); voices spread across the stereo field."""
        for i, root in enumerate(roots.split()):
            notes = self.key.chord(root)
            at = (bar0 + i * bars_each) * self.bar / self.beat
            beats = bars_each * self.bar / self.beat
            for j, m in enumerate(notes):
                self.note(inst, at, m + 12 * octave, beats, vel, pan + spread * (j - 1), rev, human=0.03)

    def arp(self, inst, bar0, roots, pattern, step_beats, octave=0, vel=0.6, pan=0.0, rev=0.45, bars_each=1):
        """Arpeggiates each bar's chord: pattern indexes chord tones (0-2, 3+ = up an octave)."""
        per_bar = int(round(bars_each * self.bar / self.beat / step_beats))
        for i, root in enumerate(roots.split()):
            notes = self.key.chord(root)
            for s in range(per_bar):
                p = pattern[s % len(pattern)]
                if p is None: continue
                m = notes[p % 3] + 12 * (p // 3) + 12 * octave
                at = (bar0 + i * bars_each) * self.bar / self.beat + s * step_beats
                self.note(inst, at, m, step_beats * 1.5, vel * (1.0 if s % 4 == 0 else 0.8), pan, rev)

    def drums(self, inst, bar0, bars, pattern, steps=16, vel=0.8, pan=0.0, rev=0.25):
        """A step pattern repeated for `bars`: 'x' loud, 'o' soft, '.' rest."""
        step = self.bar / self.beat / steps
        for b in range(bars):
            for s, c in enumerate(pattern):
                if c == ".": continue
                self.note(inst, (bar0 + b) * self.bar / self.beat + s * step, 40, step,
                          vel * (1.0 if c == "x" else 0.5), pan, rev, human=0.006)

    def render(self):
        n = self.dry.shape[1]
        L = int(SR * self.length)
        ir = hall(self.reverb, self.r)
        size = n + ir.shape[1]
        wet = np.zeros((2, size))
        for c in range(2):
            wet[c] = np.fft.irfft(np.fft.rfft(self.send[c], size) * np.fft.rfft(ir[c], size), size)
        mix = np.zeros((2, size))
        mix[:, :n] += self.dry
        mix += wet * self.wet * (np.abs(self.send).max() / (np.abs(wet).max() or 1)) * 2.2
        # Fold everything past the loop's end back onto its start: a seamless loop.
        out = mix[:, :L].copy()
        rest = mix[:, L:]
        for k in range(0, rest.shape[1], L):
            seg = rest[:, k:k + L]
            out[:, :seg.shape[1]] += seg
        out -= out.mean(axis=1, keepdims=True)
        # Gentle bus compression: a soft knee on the peaks, then -1 dBFS.
        out = out / (np.percentile(np.abs(out), 99.9) or 1)
        out = np.tanh(out * 0.9) / np.tanh(0.9)
        return out / np.abs(out).max() * 0.89 * self.level


def hall(seconds, r):
    """A stereo hall: early reflections, then a tail that darkens as it decays."""
    n = int(SR * seconds * 1.4)
    x = tt(n)
    ir = np.zeros((2, n))
    for c in range(2):
        bright = bandpass(r.standard_normal(n), 200, 7000) * np.exp(-x / (seconds * 0.12))
        dark = bandpass(r.standard_normal(n), 120, 2200) * np.exp(-x / (seconds * 0.22))
        ir[c] = bright * 0.6 + dark
        pre = int(SR * 0.025)
        ir[c] = np.concatenate([np.zeros(pre), ir[c][:-pre]])
        for d_, g in [(0.011, 0.6), (0.019, 0.45), (0.031, 0.35), (0.043, 0.3)]:
            ir[c, int(SR * (d_ + 0.004 * c))] += g * 4
    return ir / np.sqrt((ir ** 2).sum(axis=1, keepdims=True))


# --- The tracks -----------------------------------------------------------------------
# The main theme (D minor), used by the title and, in pieces, by battle and boss.
THEME_A = "1:1.5 2:0.5 b3:2 | 4:1 b3:1 1:2 | 5:1.5 4:0.5 b3:1 5:1 | 4:3 r:1 | " \
          "1':1.5 b7:0.5 5:2 | b6:1 5:1 4:1 b3:1 | 4:1.5 b3:0.5 2:1 1:1 | 2:1 1:1 7,:2"
THEME_B = "5:2 b6:1 5:1 | 4:2 b3:2 | b3:1 4:1 5:1 b7:1 | 1':4 | " \
          "1':1.5 2':0.5 b3':2 | 2':1 1':1 b7:2 | b6:1 5:1 4:1 b3:1 | 2:4"


def title():
    k = Key(62, "aeolian")   # D
    T = Track("title", 66, k, 24, seed=11, reverb=3.4, wet=0.38, level=0.85)
    prog = "1 b6 b3 b7 1 b6 4 5M"
    # Intro: harp alone over a held fifth.
    T.arp(harp, 0, "1 b6 b3 b7", [0, 1, 2, 3, 2, 1, 2, 1], 0.5, octave=-1, vel=0.45, pan=-0.2)
    T.note(drone, 0, 38, 16, 0.35, -0.1, 0.5)
    T.note(drone, 0, 45, 16, 0.25, 0.1, 0.5)
    # A: the horn takes the theme, strings under it.
    T.chords(pad_lo, 4, prog, octave=-1, vel=0.32, rev=0.55)
    T.arp(harp, 4, prog, [0, 2, 3, 2, 4, 2, 3, 2], 0.5, octave=-1, vel=0.35, pan=-0.3)
    T.line(horn, 4, THEME_A, octave=-1, vel=0.75, pan=0.15, rev=0.45)
    # B: the strings take it up an octave, the choir under, a taiko on each bar.
    T.chords(choir, 12, prog, octave=-1, vel=0.3, rev=0.6)
    T.chords(strings, 12, prog, octave=-1, vel=0.3, rev=0.5, spread=0.5)
    T.line(strings, 12, THEME_B, octave=0, vel=0.7, pan=-0.1, rev=0.5)
    T.line(horn, 12, THEME_B, octave=-1, vel=0.4, pan=0.25, rev=0.5)
    T.drums(taiko, 12, 8, "x.......o.......", vel=0.55, rev=0.35)
    T.note(swell, 11 * 4, 40, 4, 0.25, 0, 0.3)
    # Outro: back to the harp, the theme's first bars on the flute.
    T.arp(harp, 20, "1 b6 4 5M", [0, 1, 2, 3, 2, 1, 2, 1], 0.5, octave=-1, vel=0.4, pan=-0.2)
    T.chords(pad_lo, 20, "1 b6 4 5M", octave=-1, vel=0.28)
    T.line(flute, 20, "1':1.5 b7:0.5 5:2 | b6:1 5:1 4:2 | 4:1.5 b3:0.5 2:2 | 2:1 1:1 7,:2", vel=0.45, pan=0.2)
    return T


def night():
    k = Key(57, "aeolian")   # A
    T = Track("night", 58, k, 24, seed=21, reverb=3.8, wet=0.42, level=0.6)
    prog = "1 1 b6 b6 b3 b3 5m 5m"
    for rep in range(3):
        b0 = rep * 8
        T.arp(harp, b0, prog, [0, 1, 2, 3, 4, 3, 2, 1], 0.5, octave=-1, vel=0.32, pan=-0.25)
        T.note(drone, b0 * 4, 33, 32, 0.32, 0, 0.6)
        T.note(drone, b0 * 4, 40, 32, 0.2, 0.2, 0.6)
    # The flute, sparse, a phrase every other pair of bars.
    T.line(flute, 2, "5:2 4:1 b3:1 | 2:3 r:1", vel=0.4, pan=0.25, rev=0.6)
    T.line(flute, 6, "b3:1 4:1 5:2 | b6:1.5 5:0.5 4:2", vel=0.4, pan=0.25, rev=0.6)
    T.line(flute, 10, "1':2 b7:1 5:1 | b6:3 r:1", vel=0.38, pan=0.25, rev=0.6)
    T.line(flute, 14, "5:1 4:1 b3:1 2:1 | 1:4", vel=0.38, pan=0.25, rev=0.6)
    # Unease: a low string swell on the flat sixth, a far bell that doesn't belong.
    T.chords(strings, 16, "b6 b6", octave=-1, vel=0.22, rev=0.7, bars_each=2)
    T.note(bell, 17 * 4 + 2, k.degree("#4'"), 2, 0.12, 0.6, 0.9)
    T.note(bell, 21 * 4 + 1, k.degree("b2'"), 2, 0.1, -0.6, 0.9)
    T.line(flute, 18, "b3':2 2':1 1':1 | b7:2 5:2", vel=0.32, pan=0.25, rev=0.7)
    T.line(flute, 22, "4:2 b3:1 2:1 | 1:4", vel=0.3, pan=0.25, rev=0.7)
    return T


def steppe():
    k = Key(52, "dorian")   # E
    T = Track("steppe", 80, k, 24, seed=31, reverb=2.8, wet=0.34, level=0.72)
    prog = "1 4M 1 4M b7 4M 1 1"
    for rep in range(3):
        b0 = rep * 8
        T.arp(lute, b0, prog, [0, 2, 3, 2, 1, 2, 3, 2], 0.5, octave=0, vel=0.42, pan=-0.35)
        T.note(drone, b0 * 4, 28, 32, 0.3, 0, 0.5)
        T.note(drone, b0 * 4, 35, 32, 0.22, 0.15, 0.5)
        T.drums(frame_drum, b0, 8, "x.....o.x...o...", vel=0.4, pan=0.2)
        T.drums(shaker, b0, 8, "..o...o...o...o.", vel=0.25, pan=0.4)
    T.chords(strings, 8, prog, octave=-1, vel=0.26, rev=0.55, spread=0.6)
    T.chords(strings, 16, prog, octave=-1, vel=0.3, rev=0.55, spread=0.6)
    A = "5:1.5 6:0.5 5:1 4:1 | b3:2 2:1 1:1 | 2:1 b3:1 4:1 6:1 | 5:4 | " \
        "1':1.5 b7:0.5 6:1 5:1 | 6:2 5:1 4:1 | b3:1 4:1 2:1 b7,:1 | 1:4"
    T.line(flute, 8, A, vel=0.5, pan=0.2, rev=0.45)
    T.line(flute, 16, A, octave=0, vel=0.45, pan=0.2, rev=0.45)
    T.line(strings, 16, A, octave=-1, vel=0.35, pan=-0.15, rev=0.5)
    return T


def camp():
    k = Key(55, "mixolydian")   # G
    T = Track("camp", 96, k, 24, seed=41, reverb=2.0, wet=0.28, level=0.7)
    prog = "1 4 1 b7M 1 4 2m 5m"
    for rep in range(3):
        b0 = rep * 8
        T.arp(lute, b0, prog, [0, 1, 2, 1, 3, 1, 2, 1], 0.5, octave=0, vel=0.45, pan=-0.3)
        T.arp(pluck, b0, prog, [0, None, None, None, 0, None, 2, None], 0.5, octave=-2, vel=0.5, pan=0.0)
        T.drums(frame_drum, b0, 8, "x...o...x.o.o...", vel=0.4, pan=0.25)
        T.drums(shaker, b0, 8, "o.o.o.o.o.o.o.o.", vel=0.18, pan=0.45)
    A = "3:1 4:1 5:1 3:1 | 4:2 6:2 | 5:1 3:1 1:1 3:1 | b7,:2 2:2 | " \
        "3:1 4:1 5:1 1':1 | 6:2 4:2 | 2:1 3:1 4:1 2:1 | 5,:2 7,:2"
    T.line(flute, 8, A, vel=0.5, pan=0.2, rev=0.35)
    T.line(flute, 16, A.replace("1':1", "3':1"), vel=0.5, pan=0.2, rev=0.35)
    T.chords(pad_lo, 16, prog, octave=-1, vel=0.22, rev=0.4, spread=0.5)
    return T


def dungeon():
    k = Key(49, "phrygian")   # C#
    T = Track("dungeon", 50, k, 16, seed=51, reverb=5.0, wet=0.5, level=0.65)
    T.note(drone, 0, 25, 64, 0.4, 0, 0.6)
    T.note(drone, 0, 32, 64, 0.25, -0.3, 0.6)
    T.note(drone, 32, 26, 16, 0.2, 0.4, 0.7)    # the flat second rubbing against the root
    for b in range(16):
        T.note(taiko, b * 4, 40, 1, 0.25 if b % 2 else 0.35, 0, 0.6)
    T.chords(choir, 4, "1 b2 1 b7", octave=-1, vel=0.18, rev=0.8, bars_each=2)
    T.chords(strings, 12, "1 b2", octave=-1, vel=0.18, rev=0.8, bars_each=2)
    for at, deg, p in [(6, "5'", 0.5), (17, "b2''", -0.5), (27, "4'", 0.3), (38, "b6'", -0.4), (49, "1''", 0.6), (58, "b3'", -0.2)]:
        T.note(bell, at, k.degree(deg), 2, 0.13, p, 0.9)
    T.line(flute, 8, "5:3 b6:1 | 5:4 | r:4 | b2':2 1':2", vel=0.22, pan=0.3, rev=0.8)
    return T


def battle():
    k = Key(50, "aeolian")   # D
    T = Track("battle", 138, k, 32, seed=61, reverb=2.2, wet=0.26)
    prog = "1 1 b6 b7 1 1 4 5M"

    def ostinato(b0, bars_prog, vel=0.55):
        for i, root in enumerate(bars_prog.split()):
            r0 = k.chord(root)[0] - 12
            for s, o in enumerate([0, 0, 12, 0, 0, 0, 12, 0, 0, 0, 12, 0, 0, 12, 0, 12]):
                T.note(spiccato, (b0 + i) * 4 + s * 0.25, r0 + o, 0.25, vel * (1 if s % 4 == 0 else 0.7), -0.2, 0.2)

    def drums(b0, bars, full=True):
        T.drums(taiko, b0, bars, "x..o..x.x.o.x..o" if full else "x.......x.......", vel=0.75, rev=0.25)
        if full:
            T.drums(snare, b0, bars, "....x.......x..o", vel=0.45, pan=0.15)
            T.drums(shaker, b0, bars, "oooooooooooooooo", vel=0.15, pan=0.35)

    ostinato(0, "1 1 1 1")
    drums(0, 4, full=False)
    T.note(swell, 3 * 4, 40, 4, 0.3, 0, 0.3)
    # A: the theme on horns over the ostinato.
    ostinato(4, prog)
    drums(4, 8)
    T.chords(strings, 4, prog, octave=-1, vel=0.3, rev=0.35, spread=0.5)
    T.line(horn, 4, THEME_A, octave=0, vel=0.7, pan=0.15, rev=0.3)
    # B: strings high, horns answer, choir.
    ostinato(12, prog)
    drums(12, 8)
    T.chords(choir, 12, prog, octave=-1, vel=0.28, rev=0.5)
    T.line(strings, 12, THEME_B, octave=1, vel=0.6, pan=-0.15, rev=0.35)
    T.line(horn, 12, THEME_B, octave=0, vel=0.45, pan=0.25, rev=0.35)
    T.note(swell, 19 * 4, 40, 4, 0.3, 0, 0.3)
    # Bridge: the drums alone, then a climb.
    T.drums(taiko, 20, 4, "x.x.x..ox.x.xooo", vel=0.8, rev=0.3)
    ostinato(22, "b6 5M", vel=0.6)
    T.chords(horn, 20, "b6 b6 b7 5M", octave=-1, vel=0.45, rev=0.35)
    T.note(swell, 23 * 4, 40, 4, 0.35, 0, 0.3)
    # A': everything.
    ostinato(24, prog)
    drums(24, 8)
    T.chords(strings, 24, prog, octave=-1, vel=0.35, rev=0.35, spread=0.5)
    T.chords(choir, 24, prog, octave=-1, vel=0.22, rev=0.5)
    T.line(horn, 24, THEME_A, octave=0, vel=0.7, pan=0.15, rev=0.3)
    T.line(strings, 24, THEME_A, octave=1, vel=0.45, pan=-0.2, rev=0.35)
    return T


def boss():
    k = Key(52, "phrygian")   # E
    T = Track("boss", 150, k, 32, seed=71, reverb=3.0, wet=0.3)
    prog = "1 1 b2 1 b7 b6 b2 5M"

    def ostinato(b0, bars_prog, vel=0.6):
        for i, root in enumerate(bars_prog.split()):
            r0 = k.chord(root)[0] - 12
            for s, o in enumerate([0, 0, 1, 0, 0, 0, 12, 0, 0, 0, 1, 0, 12, 0, 7, 0]):
                T.note(spiccato, (b0 + i) * 4 + s * 0.25, r0 + o, 0.25, vel * (1 if s % 4 == 0 else 0.7), -0.25, 0.2)

    def drums(b0, bars):
        T.drums(taiko, b0, bars, "x.ox..x.x.ox.xox", vel=0.8, rev=0.25)
        T.drums(snare, b0, bars, "....x.......x.x.", vel=0.5, pan=0.15)
        for b in range(bars):
            T.note(boom, (b0 + b) * 4, 40, 1, 0.45 if b % 2 == 0 else 0.0, 0, 0.3)

    chant = "1:1 1:1 b2:1 1:1 | b7,:1 1:1 b3:2 | b2:1 b2:1 b3:1 b2:1 | 1:4 | " \
            "5:1 5:1 b6:1 5:1 | 4:1 b3:1 b2:2 | b3:1 4:1 5:1 b6:1 | 5:2 3:2"
    ostinato(0, "1 1 1 1")
    T.drums(taiko, 0, 4, "x.......x...x...", vel=0.8)
    T.line(choir, 0, "1:4 | b2:4 | 1:4 | b2:4", octave=-1, vel=0.4, rev=0.6)
    ostinato(4, prog)
    drums(4, 8)
    T.line(choir, 4, chant, octave=0, vel=0.55, rev=0.45)
    T.chords(horn, 4, prog, octave=-1, vel=0.4, rev=0.3, spread=0.4)
    ostinato(12, prog)
    drums(12, 8)
    T.line(horn, 12, chant, octave=0, vel=0.7, pan=0.15, rev=0.3)
    T.line(strings, 12, chant, octave=1, vel=0.45, pan=-0.2, rev=0.35)
    T.chords(choir, 12, prog, octave=-1, vel=0.35, rev=0.5)
    T.note(swell, 19 * 4, 40, 4, 0.35, 0, 0.3)
    T.drums(taiko, 20, 4, "xxx.x.x.xxx.xoxo", vel=0.85, rev=0.3)
    T.line(choir, 20, "b2':4 | 1':4 | b7:4 | 5:2 3:2", octave=0, vel=0.5, rev=0.5)
    T.note(swell, 23 * 4, 40, 4, 0.4, 0, 0.3)
    ostinato(24, prog)
    drums(24, 8)
    T.line(choir, 24, chant, octave=0, vel=0.5, rev=0.45)
    T.line(horn, 24, chant, octave=0, vel=0.65, pan=0.15, rev=0.3)
    T.line(strings, 24, chant, octave=1, vel=0.4, pan=-0.2, rev=0.35)
    return T


TRACKS = {"title": title, "night": night, "steppe": steppe, "camp": camp, "dungeon": dungeon, "battle": battle, "boss": boss}


def main():
    import soundfile as sf
    names = sys.argv[1:] or list(TRACKS)
    os.makedirs(OUT, exist_ok=True)
    for name in names:
        T = TRACKS[name]()
        audio = T.render()
        path = os.path.join(OUT, f"music_{name}.ogg")
        data = np.ascontiguousarray(audio.T.astype(np.float32))
        # libsndfile's Vorbis writer crashes on one big write: feed it in blocks.
        with sf.SoundFile(path, "w", SR, 2, format="OGG", subtype="VORBIS", compression_level=0.55) as f:
            for k in range(0, len(data), 8192):
                f.write(data[k:k + 8192])
        print(f"music_{name}.ogg  {T.length:.1f}s  {T.count} notes  {os.path.getsize(path) // 1024} KB")


if __name__ == "__main__":
    main()
