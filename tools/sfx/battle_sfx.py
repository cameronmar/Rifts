"""The battle sounds, second pass: hits, weapon impacts, parries, clangs and
blocks. Original, synthesised, no samples.  python tools/sfx/battle_sfx.py
(make_sfx.py's own hit/parry/... are the first pass and no longer written).

Every sound comes in three takes (sfx_<name>.wav, _2, _3; Sfx.kt picks one at
random and still nudges the pitch) so a fight doesn't sound stamped out.

How they are built:
- A hit is layers that each do one job: a snap (the first 3 ms, so it reads
  on a phone speaker), a punch (a sine dropping 150 -> 50 Hz, driven into
  saturation so it's felt), the flesh (a grainy mid thump, 200-1500 Hz), and a
  small room so it sits in a place. The weapon's impact plays on top of it:
  a blade's slice and a short ring, a blunt weapon's bone crunch, an axe's chop.
- A body thud (a launched enemy slammed down): a deep driven thump, a slap,
  gear rattling and dirt scattering.
- A parry is two blades meeting: a hard click, then each blade ringing in its
  own bending modes (a free bar: 1, 2.76, 5.40, 8.93, 13.3 x the fundamental),
  every mode a close pair that beats so the ring shimmers, a scrape where the
  edges slide (noise through the same modes), and a hall tail.
"""
import os
import sys
import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import make_sfx as M   # noqa: E402  (its helpers and writer)

SR = M.SR
BAR = [1.0, 2.757, 5.404, 8.933, 13.344, 19.0]   # a free-free bar's bending modes


def n_of(d):
    return int(SR * d)


def tt(n):
    return np.arange(n) / SR


def noise(r, n):
    return r.standard_normal(n)


def bandn(r, n, lo, hi):
    return M.band(noise(r, n), lo, hi)


def dec(n, a, d, curve=1.0):
    x = tt(n)
    return np.clip(x / max(a, 1e-5), 0, 1) * np.exp(-np.maximum(0, x - a) / d) ** curve


def drop(n, f0, f1, k=18.0):
    """A sine whose pitch falls fast from f0 towards f1 (a kick's body)."""
    x = tt(n)
    f = f1 + (f0 - f1) * np.exp(-x * k)
    return np.sin(2 * np.pi * np.cumsum(f) / SR)


def drive(s, k):
    return np.tanh(s * k) / np.tanh(k)


def room(sig, r, size=0.25, wet=0.18, bright=5000):
    """A small space: convolution with decaying noise (early taps, then a tail).
    The dry sound fades over its last fifth first, so nothing stops dead."""
    k = len(sig) // 5
    sig = sig.copy(); sig[-k:] *= np.linspace(1, 0, k) ** 2
    n = n_of(size * 3)
    x = tt(n)
    ir = M.band(noise(r, n), 150, bright) * np.exp(-x / size)
    for d_, g in [(0.007, 0.5), (0.013, 0.35), (0.021, 0.25)]:   # early reflections
        k = n_of(d_)
        ir[k] += g * 3
    ir[0] = 0
    ir /= np.sqrt(np.sum(ir ** 2)) or 1
    L = len(sig) + n
    wetsig = np.fft.irfft(np.fft.rfft(sig, L) * np.fft.rfft(ir, L), L)
    out = np.zeros(L)
    out[:len(sig)] += sig
    return out + wetsig * wet * (np.max(np.abs(sig)) / (np.max(np.abs(wetsig)) or 1))


def place(out, s, at):
    k = n_of(at)
    m = min(len(s), len(out) - k)
    if m > 0: out[k:k + m] += s[:m]
    return out


# --- Hits -------------------------------------------------------------------------
def hit(r, heavy=False):
    d = 0.55 if heavy else 0.36
    n = n_of(d)
    snap = bandn(r, n, 1800, 9000) * dec(n, 0.0002, 0.004)
    punch = drive(drop(n, 170 if heavy else 190, 46 if heavy else 58, 22 if heavy else 30) *
                  dec(n, 0.0008, 0.11 if heavy else 0.06), 2.4 if heavy else 1.8)
    # Flesh: grains of mid noise packed into the first 40 ms, a wet thump.
    grains = noise(r, n) * (0.4 + (r.random(n) > 0.55))
    flesh = M.band(grains, 220, 1500) * dec(n, 0.001, 0.035 if heavy else 0.025, 1.2)
    slap = bandn(r, n, 900, 3500) * dec(n, 0.0005, 0.012)
    s = snap * 0.9 + punch * 1.0 + flesh * 0.9 + slap * 0.5
    if heavy:   # the follow-through: something gives, a low crunch under it
        crunch = M.band(noise(r, n) * (r.random(n) > 0.8), 300, 2400) * dec(n, 0.004, 0.06)
        s = s + place(np.zeros(n), crunch, 0.012) * 0.7
    s = drive(s / (np.max(np.abs(s)) or 1), 1.6)
    return room(s, r, 0.18 if heavy else 0.13, 0.16)


def impact(r, kind):
    if kind == "blade":   # a cut: a bright slice falling in pitch and a short edge ring
        d = 0.32
        n = n_of(d)
        sl = M.sweep_noise(0.09, 7000, 2200, 0.5)
        slice_ = place(np.zeros(n), sl * np.exp(-tt(len(sl)) / 0.03), 0.0)
        ring = M.partials(d, 2300 + 300 * r.random(), [1, 1.48, 2.31], [0.05, 0.035, 0.02], [0.4, 0.3, 0.2])
        tick = bandn(r, n, 3000, 11000) * dec(n, 0.0002, 0.003)
        s = slice_ * 1.6 + ring * 0.5 + tick * 0.45
        return room(s, r, 0.12, 0.14, 8000)
    if kind == "blunt":   # bone: a hard knock and a splintering crunch
        d = 0.4
        n = n_of(d)
        knock = drive(drop(n, 260, 90, 40) * dec(n, 0.0005, 0.04), 2.0)
        crunch = M.band(noise(r, n) * (r.random(n) > 0.7), 500, 4000) * dec(n, 0.002, 0.05, 1.3)
        crack = bandn(r, n, 2000, 7000) * dec(n, 0.0002, 0.006)
        return room(knock * 1.0 + crunch * 0.8 + crack * 0.7, r, 0.15, 0.15)
    # axe: a chop, a hollow wooden thunk from the haft, a cleave
    d = 0.38
    n = n_of(d)
    chop = bandn(r, n, 700, 5000) * dec(n, 0.0004, 0.022)
    thunk = M.partials(d, 180 + 20 * r.random(), [1, 2.3, 3.9], [0.06, 0.035, 0.02], [1, 0.4, 0.2])
    cleave = M.sweep_noise(0.12, 3500, 900, 0.6)
    s = chop * 1.0 + thunk * 0.6 + place(np.zeros(n), cleave * np.exp(-tt(len(cleave)) / 0.04), 0.004) * 0.5
    return room(s, r, 0.14, 0.15)


# --- Steel on steel ----------------------------------------------------------------
def blade_ring(r, n, base, length, bright):
    """One blade struck: its bending modes, each a beating pair, high ones short."""
    x = tt(n)
    s = np.zeros(n)
    for i, ratio in enumerate(BAR):
        f = base * ratio * (1 + 0.004 * r.standard_normal())
        if f > SR * 0.45: break
        amp = (0.9 ** i) * (bright ** max(0, i - 1)) * (0.5 + 0.5 * r.random())
        tau = length * (0.9 if i in (1, 2) else 0.55) / (1 + 0.15 * i)   # modes 2-3 sing longest
        beat = 0.8 + 2.5 * r.random()
        ph1, ph2 = r.random() * 6.28, r.random() * 6.28
        s += amp * (np.sin(2 * np.pi * f * x + ph1) + 0.7 * np.sin(2 * np.pi * (f + beat) * x + ph2)) * np.exp(-x / tau)
    return s


def scrape(r, n, freqs, at, length):
    """Edges sliding: noise through narrow peaks at the blades' modes, a swell and fade."""
    N = n_of(length)
    S = np.fft.rfft(noise(r, N))
    f = np.fft.rfftfreq(N, 1 / SR)
    mask = np.zeros_like(f)
    for fc in freqs:
        mask += np.exp(-((f - fc) / (fc * 0.012)) ** 2)
    mask += 0.08 * ((f > 3000) & (f < 9000))
    s = np.fft.irfft(S * mask, N)
    x = tt(N)
    s *= np.sin(np.pi * np.clip(x / length, 0, 1)) ** 1.5 * np.exp(-x / (length * 0.6))
    return place(np.zeros(n), s, at)


def parry(r):
    d = 1.5
    n = n_of(d)
    b1 = 480 + 120 * r.random()
    b2 = b1 * (1.27 + 0.1 * r.random())
    click = bandn(r, n, 2500, 14000) * dec(n, 0.0001, 0.0025) * 2.2
    body = drop(n, 420, 250, 60) * dec(n, 0.0003, 0.02)
    ring = blade_ring(r, n, b1, 0.5, 0.95) + 0.8 * blade_ring(r, n, b2, 0.42, 0.9)
    edges = scrape(r, n, [b1 * BAR[2], b1 * BAR[3], b2 * BAR[2], b2 * BAR[3]], 0.015, 0.22)
    s = click + body * 0.5 + ring * 0.42 + edges * 0.9
    s = drive(s / (np.max(np.abs(s)) or 1), 1.4)
    return room(s, r, 0.45, 0.22, 9000)[:n_of(2.2)]


def clang(r):
    """A blade caught on the player's guard: steel, but shorter and duller than a parry."""
    d = 0.8
    n = n_of(d)
    b = 380 + 100 * r.random()
    click = bandn(r, n, 2000, 11000) * dec(n, 0.0001, 0.003) * 1.6
    thud = drive(drop(n, 220, 90, 35) * dec(n, 0.0005, 0.05), 1.8)
    ring = blade_ring(r, n, b, 0.26, 0.75) + 0.6 * blade_ring(r, n, b * 1.33, 0.2, 0.7)
    s = click + thud * 0.8 + ring * 0.38
    return room(s / (np.max(np.abs(s)) or 1), r, 0.3, 0.18, 8000)


def block(r):
    """A blow taken on a shield or armour: a heavy wooden knock with the boss's ring."""
    d = 0.55
    n = n_of(d)
    knock = drive(drop(n, 200, 75, 25) * dec(n, 0.0005, 0.07), 2.2)
    wood = M.partials(d, 150 + 20 * r.random(), [1, 1.9, 2.8, 4.1], [0.06, 0.04, 0.03, 0.015], [1, 0.6, 0.4, 0.2])
    boss = blade_ring(r, n, 700 + 80 * r.random(), 0.18, 0.6)
    grit = bandn(r, n, 1000, 6000) * dec(n, 0.0003, 0.01)
    s = knock + wood * 0.5 + boss * 0.18 + grit * 0.6
    return room(s / (np.max(np.abs(s)) or 1), r, 0.2, 0.16)


def thud(r):
    """A body slammed into the ground (cinematic combat B, a launched enemy landing): a deep
    driven thump felt more than heard, the body's slap and gear rattling, and dirt scattering."""
    d = 0.7
    n = n_of(d)
    body = drive(drop(n, 120 + 15 * r.random(), 38, 14) * dec(n, 0.001, 0.16), 2.6)
    slap = M.band(noise(r, n), 250, 1800) * dec(n, 0.0008, 0.03, 1.2)
    rattle = M.band(noise(r, n) * (r.random(n) > 0.93), 1500, 7000) * dec(n, 0.01, 0.09)
    grit = M.band(noise(r, n) * (r.random(n) > 0.85), 600, 5000) * dec(n, 0.02, 0.18)
    s = body * 1.0 + slap * 0.55 + place(np.zeros(n), rattle, 0.015) * 0.35 + place(np.zeros(n), grit, 0.03) * 0.3
    return room(s / (np.max(np.abs(s)) or 1), r, 0.22, 0.14, 3500)


def main():
    takes = [("hit", lambda r: hit(r), 0.95), ("hit_heavy", lambda r: hit(r, True), 0.98),
             ("impact_blade", lambda r: impact(r, "blade"), 0.85), ("impact_blunt", lambda r: impact(r, "blunt"), 0.9),
             ("impact_axe", lambda r: impact(r, "axe"), 0.9),
             ("parry", parry, 0.95), ("clang", clang, 0.9), ("block", block, 0.85),
             ("body_thud", thud, 0.95)]
    for name, fn, peak in takes:
        for k in range(3):
            r = np.random.default_rng(1000 + 37 * k + sum(map(ord, name)))
            M.write(name if k == 0 else f"{name}_{k + 1}", fn(r), peak)


if __name__ == "__main__":
    main()
