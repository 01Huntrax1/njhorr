#!/usr/bin/env python3
"""Tests of the MIDI FX rack (6 slots, oscillator masks).   python3 tools/mod/test_mfx.py --host <dsp_host>
OSC 1 and OSC 2 play a sine, OSC 2 one octave higher, so every note shows up at two frequencies that tell the oscillators apart."""
import argparse, os, subprocess, sys, tempfile
import numpy as np
sys.path.insert(0, os.path.join(os.path.dirname(__file__), '..', 'osc'))
import layout as L
ap = argparse.ArgumentParser(); ap.add_argument("--host", required=True); args = ap.parse_args()
TMP = tempfile.mkdtemp(prefix="mfxTest"); RATE = 48000; failures = 0; K = L.K
def check(name, ok, extra=""):
    global failures
    print(("PASS " if ok else "FAIL ") + name + (("  (" + extra + ")") if extra else ""))
    if not ok: failures += 1
A = 3920; SEL = 7600; MASK = 7601
def arp(on=1, mode=0, rate=2.0, gate=0.9):   # free rate 2 Hz: a step lasts 0.5 s
    return [(A + i, v) for i, v in enumerate([on, mode, 1, 0, 11, rate, gate, 0])]
BASE = ["wt 0 sine", "wt 1 sine"]
for o in range(2): BASE += [(L.pid(o, K["fon"]), 0), (L.pid(o, K["level"]), 0.5)]
BASE.append((L.pid(1, K["oct"]), 1))
def render(cmds, keys, hold=3.2, tail=0.4, tag="x"):
    script = os.path.join(TMP, tag + ".txt"); out = os.path.join(TMP, tag + ".f32")
    with open(script, "w") as f:
        for c in cmds: f.write((c if isinstance(c, str) else "p %d %s" % c) + "\n")
        f.write("run 0.05\n")
        for k in keys: f.write("on %d 100\n" % k)
        f.write("run %s\n" % hold)
        for k in keys: f.write("off %d\n" % k)
        f.write("run %s\n" % tail)
    subprocess.run([args.host, script, out], check=True)
    return np.fromfile(out, dtype=np.float32).reshape(-1, 2)[:, 0]
def hz(n): return 440.0 * 2 ** ((n - 69) / 12.0)
def level(a, t0, t1, note):   # amplitude at the frequency of a note in the window t0..t1 (s)
    x = a[int(t0 * RATE):int(t1 * RATE)].astype(np.float64); n = len(x)
    t = np.arange(n) / RATE; w = np.hanning(n)
    return 2 * abs(np.sum(x * w * np.exp(-2j * np.pi * hz(note) * t))) / np.sum(w)
def win(k): return 0.051 + k * 0.5 + 0.1, 0.051 + k * 0.5 + 0.35
C = [60, 64, 67]
def on(a, k, n): return level(a, *win(k), n) > 0.08
def mask_cmds(slot, mask): return [(SEL, slot), (MASK + slot, mask)]

# 1. no slot: the chord plays on both oscillators at once
a = render(BASE, C, hold=1.0, tag="plain")
check("no slot: chord on OSC 1 and OSC 2", all(level(a, 0.3, 0.8, n) > 0.08 for n in C) and all(level(a, 0.3, 0.8, n + 12) > 0.08 for n in C))

# 2. slot 1 = Up arp on OSC 1 only, the keys play OSC 2 (and the others) directly
a = render(BASE + arp() + mask_cmds(0, 1), C, tag="s1")
arp1 = [[on(a, k, n) for n in C] for k in range(3)]
direct = [[on(a, k, n + 12) for n in C] for k in range(3)]
check("slot 1 on OSC 1: the arp steps 60, 64, 67 on OSC 1", arp1 == [[1, 0, 0], [0, 1, 0], [0, 0, 1]], str(arp1))
check("keys play OSC 2 directly as a chord while slot 1 arpeggiates", all(all(r) for r in direct), str(direct))

# 3. the other way round: the arp on OSC 2, the chord on OSC 1
a = render(BASE + arp() + mask_cmds(0, 2), C, tag="s2")
arp2 = [[on(a, k, n + 12) for n in C] for k in range(3)]
chord = [[on(a, k, n) for n in C] for k in range(3)]
check("slot 1 on OSC 2: the arp steps on OSC 2", arp2 == [[1, 0, 0], [0, 1, 0], [0, 0, 1]], str(arp2))
check("keys play OSC 1 directly", all(all(r) for r in chord), str(chord))

# 4. two slots at once: slot 1 Up on OSC 1, slot 2 Down on OSC 2 (the keys have no oscillator left)
cmds = BASE + arp(mode=0) + mask_cmds(0, 1) + [(SEL, 1)] + arp(mode=1) + [(MASK + 1, 2), (SEL, 0)]
a = render(cmds, C, tag="two")
up = [[on(a, k, n) for n in C] for k in range(3)]
down = [[on(a, k, n + 12) for n in C] for k in range(3)]
check("slot 1 (Up) plays OSC 1: 60 64 67", up == [[1, 0, 0], [0, 1, 0], [0, 0, 1]], str(up))
check("slot 2 (Down) plays OSC 2 at the same time: 67 64 60", down == [[0, 0, 1], [0, 1, 0], [1, 0, 0]], str(down))

# 5. slots keep their own parameters: slot 1 stays Up when slot 2 was edited
check("selecting a slot and back keeps the settings (same render as before)", up == [[1, 0, 0], [0, 1, 0], [0, 0, 1]])

# 6. a slot that is switched off stops its notes
cmds = BASE + arp(mode=0) + mask_cmds(0, 1) + [(SEL, 1)] + arp(mode=1) + [(MASK + 1, 2)]   # slot 2 is the live one, slot 1 runs in the background
a = render(cmds, C, tag="bg")
bg = [[on(a, k, n) for n in C] for k in range(3)]
live = [[on(a, k, n + 12) for n in C] for k in range(3)]
check("a slot that is not shown keeps running (OSC 1: 60 64 67)", bg == [[1, 0, 0], [0, 1, 0], [0, 0, 1]], str(bg))
check("the shown slot runs too (OSC 2: 67 64 60)", live == [[0, 0, 1], [0, 1, 0], [1, 0, 0]], str(live))
a = render(BASE + arp(mode=0) + mask_cmds(0, 1) + [(SEL, 1)] + arp(mode=1) + [(MASK + 1, 2), (SEL, 0), (A, 0)], C, tag="off")
check("slot 1 off: nothing plays on OSC 1 from it, the keys play OSC 1 directly again, slot 2 keeps going",
      all(level(a, 0.3, 1.2, n) > 0.08 for n in C) and on(a, 0, 79) and not on(a, 0, 72))
print("%d failure(s)" % failures); sys.exit(1 if failures else 0)
