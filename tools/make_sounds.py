"""Hearthedging's own little sounds, synthesized exactly as the concept preview makes them with WebAudio (the
grindstone, blade and bow sounds are the game's own, read from its archives at run time). Writes assets/sounds/*.wav,
44.1 kHz mono 16-bit, at the preview's own levels (not normalized)."""
import math, random, struct, wave, os
SR = 44100
OUT = os.path.join(os.path.dirname(__file__), '..', 'assets', 'sounds')

def write(name, xs):
    with wave.open(os.path.join(OUT, name + '.wav'), 'wb') as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR)
        w.writeframes(b''.join(struct.pack('<h', int(max(-1.0, min(1.0, x)) * 32767)) for x in xs))

def ramp(t, a, attack, dur, floor=0.0003):
    # linear up over attack, then exponential down to floor by dur (WebAudio's linear then exponential ramps)
    if t < attack: return a * t / attack
    return a * math.exp(math.log(floor / a) * (t - attack) / max(1e-6, dur - attack)) if t < dur else 0.0

def ting(f):
    # a small, quiet ring of steel when a spot comes keen: three sine partials
    n = int(SR * 0.7); out = []
    for i in range(n):
        t = i / SR; v = 0.0
        for m, a in ((1, 0.05), (2.76, 0.025), (5.4, 0.012)):
            v += math.sin(2 * math.pi * 1900 * f * m * t) * ramp(t, a, 0.004, 0.45 / m + 0.15)
        out.append(v)
    return out

class Bandpass:
    def __init__(self, f, q):
        self.set(f, q); self.x1 = self.x2 = self.y1 = self.y2 = 0.0
    def set(self, f, q):
        w = 2 * math.pi * f / SR; al = math.sin(w) / (2 * q)
        b0, b1, b2, a0, a1, a2 = al, 0, -al, 1 + al, -2 * math.cos(w), 1 - al
        self.c = (b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0)
    def __call__(self, x):
        b0, b1, b2, a1, a2 = self.c
        y = b0 * x + b1 * self.x1 + b2 * self.x2 - a1 * self.y1 - a2 * self.y2
        self.x2, self.x1, self.y2, self.y1 = self.x1, x, self.y1, y
        return y

def burst(f, q, dur, v, f2=None, seed=1):
    random.seed(seed); bp = Bandpass(f, q); n = int(SR * (dur + 0.05)); out = []
    for i in range(n):
        t = i / SR
        if f2: bp.set(f * (f2 / f) ** min(1.0, t / dur), q)
        out.append(bp(random.uniform(-1, 1)) * ramp(t, v, 0.006, dur, 0.0005))
    return out

def tone(f, dur, v, f2=None):
    n = int(SR * (dur + 0.05)); out = []; ph = 0.0
    for i in range(n):
        t = i / SR; fr = f * (f2 / f) ** min(1.0, t / dur) if f2 else f
        ph += 2 * math.pi * fr / SR; out.append(math.sin(ph) * ramp(t, v, 0.005, dur, 0.0005))
    return out

def mix(*xs):
    n = max(len(x) for x in xs); return [sum(x[i] for x in xs if i < len(x)) for i in range(n)]

write('ting_0', ting(1.0)); write('ting_1', ting(1.06)); write('ting_2', ting(0.94)); write('ting_3', ting(1.12))
write('tinglow_0', ting(0.45))                                    # a head's face coming clean: lower
write('tick_0', burst(3200, 3, 0.03, 0.18, seed=3)); write('tick_1', burst(3200 * 1.15, 3, 0.03, 0.18, seed=4))
write('whoosh_0', burst(1500, 1.2, 0.35, 0.25, 350, seed=5))
write('thrum_0', mix(tone(68, 0.7, 0.35, 62), tone(136, 0.45, 0.12)))
write('impact_0', mix(burst(420, 0.9, 0.16, 0.55, seed=6), tone(95, 0.22, 0.5, 60), burst(2400, 2, 0.05, 0.12, seed=7)))
print('sounds written')
