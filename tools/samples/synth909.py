#!/usr/bin/env python3
"""909-style one shots, synthesised from scratch (numpy, 44.1 kHz mono float): our own sounds modelled on how a TR-909 makes its drums - a sine kick with a fast
pitch drop and a click, a snare of two tone oscillators plus high-passed noise, a rim shot of short ringing pulses, a clap of several noise bursts and a tail, toms
as pitch-swept sines, hats / crash / ride as bright metallic square-wave clusters. They are not recordings of any Roland machine (no third-party samples, nothing to license).
render_all() -> [(name, float32 array)]; build_recdata.py adds them as category '909 Style'."""
import numpy as np
SR = 44100

def t_(sec): return np.arange(int(sec * SR)) / SR
def expd(t, tau): return np.exp(-t / tau)
def phase(f): return 2 * np.pi * np.cumsum(f) / SR
def noise(n, seed): return np.random.RandomState(seed).uniform(-1, 1, n)
def onepole_lp(x, fc):
    a = 1 - np.exp(-2 * np.pi * fc / SR); y = np.zeros_like(x); s = 0.0
    for i in range(len(x)): s += a * (x[i] - s); y[i] = s
    return y
def lp(x, fc, n=3):
    for _ in range(n): x = onepole_lp(x, fc)
    return x
def hp(x, fc, n=3):
    for _ in range(n): x = x - onepole_lp(x, fc)
    return x
def bp(x, lo, hi, n=3): return lp(hp(x, lo, n), hi, n)
def sat(x, k): return np.tanh(k * x) / np.tanh(k)
def fade(x, ms=3):
    n = int(ms * SR / 1000); x = x.copy(); x[-n:] *= np.linspace(1, 0, n); return x

def kick(tune=50.0, sweep=180.0, sweep_tau=0.02, decay=0.30, click=0.4, drive=1.5, length=0.7):
    t = t_(length); f = tune + sweep * expd(t, sweep_tau)
    body = np.sin(phase(f)) * (expd(t, decay) * (1 - np.exp(-t / 0.0006)))
    c = bp(noise(len(t), 1), 1500, 6000, 2) * expd(t, 0.003) * click * 2.0
    return fade(sat(body + c, drive))

def snare(tone=0.6, snappy=0.7, tone_decay=0.09, noise_decay=0.16, f1=185.0, f2=330.0, length=0.5):
    t = t_(length)
    e1 = expd(t, tone_decay); o = (np.sin(phase(np.full(len(t), f1) * (1 + 0.25 * expd(t, 0.01)))) + 0.6 * np.sin(phase(np.full(len(t), f2) * (1 + 0.15 * expd(t, 0.008))))) * e1 * tone
    n = bp(noise(len(t), 2), 1200, 5500, 2) * expd(t, noise_decay) * snappy * 2.2
    n *= (1 - np.exp(-t / 0.0004))
    return fade(sat(o + n, 1.4))

def rim(length=0.12):
    t = t_(length); x = np.zeros(len(t))
    for f, a in ((480, 1.0), (1750, 0.7), (3100, 0.35)): x += a * np.sin(2 * np.pi * f * t)
    x *= expd(t, 0.010) ; x += bp(noise(len(t), 3), 3000, 9000, 2) * expd(t, 0.002) * 1.0
    return fade(sat(x, 1.6))

def clap(bursts=4, gap=0.011, tail=0.22, lo=900.0, hi=3200.0, length=0.45):
    t = t_(length); n = bp(noise(len(t), 4), lo, hi); env = np.zeros(len(t))
    for b in range(bursts):
        s = int(b * gap * SR); tb = t[:len(t) - s]; env[s:] = np.maximum(env[s:], np.exp(-tb / 0.0035))
    env = np.maximum(env, np.concatenate([np.zeros(int((bursts - 1) * gap * SR)), expd(t[:len(t) - int((bursts - 1) * gap * SR)], tail)]) * 0.8)
    return fade(sat(n * env * 3.0, 1.5))

def tom(freq=110.0, sweep=1.7, decay=0.25, length=0.6):
    t = t_(length); f = freq * (1 + (sweep - 1) * expd(t, 0.035))
    x = np.sin(phase(f)) * expd(t, decay) * (1 - np.exp(-t / 0.0005)) + bp(noise(len(t), 5), 2000, 6000, 2) * expd(t, 0.004) * 0.5
    return fade(sat(x, 1.3))

METAL = [205.3, 304.4, 369.4, 522.7, 540.0, 800.0]
def metal(length, decay, lo=6000.0, mul=1.0, attack=0.0004):
    t = t_(length); x = np.zeros(len(t))
    for f in METAL: x += np.sign(np.sin(2 * np.pi * f * mul * t))
    x = bp(x + noise(len(t), 6) * 0.3, lo, 11000.0, 3)
    return x * expd(t, decay) * (1 - np.exp(-t / attack))

def hat_closed(decay=0.035): return fade(sat(metal(0.2, decay) * 0.9, 1.3), 5)
def hat_open(decay=0.28): return fade(sat(metal(0.9, decay) * 0.9, 1.3), 20)
def crash(): t = t_(2.2); x = metal(2.2, 0.55, 3500, 1.0) + 0.5 * metal(2.2, 0.9, 5000, 1.37); return fade(sat(x * 0.7, 1.2), 40)
def ride(): t = t_(1.6); x = metal(1.6, 0.30, 5000, 1.0) + 0.6 * np.sin(2 * np.pi * 820 * t) * expd(t, 0.25) + 0.35 * np.sin(2 * np.pi * 1530 * t) * expd(t, 0.2); return fade(sat(x * 0.6, 1.2), 30)

def render_all():
    S = [("Kick", kick()), ("Kick Long", kick(decay=0.55, length=1.0)), ("Kick Short", kick(decay=0.12, sweep_tau=0.012, length=0.35)),
         ("Kick Hard", kick(click=0.9, drive=2.8, sweep=240)), ("Kick Deep", kick(tune=42, sweep=120, sweep_tau=0.03, decay=0.5, click=0.15, drive=1.2, length=1.0)),
         ("Kick Punch", kick(tune=58, sweep=300, sweep_tau=0.015, decay=0.22, click=0.6, drive=2.0, length=0.5)),
         ("Snare", snare()), ("Snare Tight", snare(tone=0.5, snappy=0.6, tone_decay=0.05, noise_decay=0.08, length=0.3)), ("Snare Snappy", snare(tone=0.4, snappy=1.0, noise_decay=0.22)),
         ("Snare Tonal", snare(tone=1.0, snappy=0.4, tone_decay=0.14, noise_decay=0.12)), ("Snare Loose", snare(tone=0.7, snappy=0.8, tone_decay=0.12, noise_decay=0.32, length=0.7)),
         ("Rim Shot", rim()),
         ("Clap", clap()), ("Clap Tight", clap(bursts=3, gap=0.008, tail=0.12, length=0.3)), ("Clap Wide", clap(bursts=5, gap=0.014, tail=0.3, lo=700, hi=2800, length=0.6)),
         ("Tom Low", tom(85)), ("Tom Mid", tom(125)), ("Tom High", tom(180, decay=0.2)), ("Tom Low Long", tom(75, decay=0.45, length=0.9)),
         ("Hat Closed", hat_closed()), ("Hat Closed Tight", hat_closed(0.02)), ("Hat Pedal", hat_closed(0.05)), ("Hat Open", hat_open()), ("Hat Open Long", hat_open(0.5)),
         ("Crash", crash()), ("Ride", ride())]
    out = []
    for n, x in S:
        x = np.asarray(x, dtype=np.float64); x = x - x.mean() * 0.0
        out.append((n, (x / max(1e-9, np.abs(x).max()) * 0.9).astype(np.float32)))
    return out

if __name__ == "__main__":
    for n, x in render_all():
        sp = np.abs(np.fft.rfft(x * np.hanning(len(x)))); fr = np.fft.rfftfreq(len(x), 1 / SR)
        print("%-18s %.2fs  peak %.2f  centroid %5.0f Hz  dominant %5.0f Hz" % (n, len(x) / SR, np.abs(x).max(), (fr * sp).sum() / sp.sum(), fr[sp.argmax()]))
