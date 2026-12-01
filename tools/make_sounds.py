"""Hearthedging's own little sounds, synthesized (the grindstone, blade and bow sounds are the game's own, played
from its archives at run time). Writes assets/sounds/*.wav, 44.1 kHz mono 16-bit."""
import math, random, struct, wave, os
SR = 44100
OUT = os.path.join(os.path.dirname(__file__), '..', 'assets', 'sounds')

def write(name, xs):
    peak = max(1e-9, max(abs(x) for x in xs))
    with wave.open(os.path.join(OUT, name + '.wav'), 'wb') as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR)
        w.writeframes(b''.join(struct.pack('<h', int(max(-1, min(1, x / peak * 0.8)) * 32767)) for x in xs))

def env(t, a, d): return (min(1.0, t / a) if a > 0 else 1.0) * math.exp(-t / d)

def ting(seed, f0):
    # a small bright ring of steel: a few inharmonic partials, quick attack, a short decay
    random.seed(seed); n = int(SR * 0.9); out = []
    parts = [(f0, 1.0, 0.35), (f0 * 2.76, 0.5, 0.2), (f0 * 5.4, 0.25, 0.09), (f0 * 8.93, 0.12, 0.05)]
    for i in range(n):
        t = i / SR
        out.append(sum(a * math.sin(2 * math.pi * f * t + p) * env(t, 0.002, d) for (f, a, d), p in zip(parts, [random.random() * 6 for _ in parts])))
    return out

def tick(seed):
    random.seed(seed); n = int(SR * 0.06); return [random.uniform(-1, 1) * env(i / SR, 0.0005, 0.008) + 0.4 * math.sin(2 * math.pi * 2400 * i / SR) * env(i / SR, 0.0005, 0.01) for i in range(n)]

def thunk(seed):
    random.seed(seed); n = int(SR * 0.25); out = []; lp = 0
    for i in range(n):
        t = i / SR; lp += (random.uniform(-1, 1) - lp) * 0.08
        out.append(0.8 * math.sin(2 * math.pi * 95 * t) * env(t, 0.003, 0.05) + 0.6 * lp * env(t, 0.001, 0.03))
    return out

def whoosh(seed):
    random.seed(seed); n = int(SR * 0.45); out = []; lp = 0
    for i in range(n):
        t = i / SR; k = 0.02 + 0.25 * math.sin(math.pi * t / 0.45)
        lp += (random.uniform(-1, 1) - lp) * k; out.append(lp * math.sin(math.pi * t / 0.45) ** 2)
    return out

def thrum(seed):
    # a bowstring set ringing: a low string tone with a buzz, decaying
    random.seed(seed); n = int(SR * 1.2); out = []
    for i in range(n):
        t = i / SR; v = 0
        for h in range(1, 9):
            v += math.sin(2 * math.pi * 110 * h * t * (1 + 0.0007 * h)) / h ** 1.2
        out.append(v * env(t, 0.004, 0.32))
    return out

for k, f in enumerate([2960, 3320, 3710, 4180]):
    write(f'ting_{k}', ting(k, f))
for k in range(3):
    write(f'tick_{k}', tick(10 + k))
for k in range(3):
    write(f'thunk_{k}', thunk(20 + k))
write('whoosh_0', whoosh(30)); write('whoosh_1', whoosh(31))
write('thrum_0', thrum(40))
print('sounds written')
