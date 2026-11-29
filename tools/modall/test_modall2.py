#!/usr/bin/env python3
"""Tests of the second batch of generic modulation destinations (tools/modall/build_modall2.py: Main / Bus FX slots 1..10, Swarm, Table EQ).   python3 tools/modall/test_modall2.py --host <dsp_host>"""
import argparse, json, os, subprocess, sys, tempfile
import numpy as np
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'osc'))
import layout as L
ap = argparse.ArgumentParser(); ap.add_argument("--host", required=True); args = ap.parse_args()
HERE = os.path.dirname(os.path.abspath(__file__)); ids = json.load(open(os.path.join(HERE, "ids2.json"))); K = {r[0]: k for k, r in enumerate(ids)}
TMP = tempfile.mkdtemp(prefix="modall2"); RATE = 48000; failures = 0
def check(name, ok, extra=""):
    global failures
    print(("PASS " if ok else "FAIL ") + name + (("  (" + extra + ")") if extra else ""))
    if not ok: failures += 1
def render(cmds, hold=1.5, tag="x", note=45, tail=""):
    script = os.path.join(TMP, tag + ".txt"); out = os.path.join(TMP, tag + ".f32")
    with open(script, "w") as f:
        for c in cmds: f.write((c if isinstance(c, str) else "p %d %s" % c) + "\n")
        f.write("run 0.05\non %d 100\nrun %s\n%soff %d\nrun 0.3\n" % (note, hold, tail, note))
    subprocess.run([args.host, script, out], check=True)
    return np.fromfile(out, dtype=np.float32).reshape(-1, 2).astype(np.float64)
def hi(a, t0, t1, w=0.02, f0=3000):    # high-band energy per window
    r = []
    for i in range(int((t1 - t0) / w)):
        x = a[int((t0 + i * w) * RATE):int((t0 + (i + 1) * w) * RATE), 0]; X = np.abs(np.fft.rfft(x * np.hanning(len(x)))) ** 2; f = np.fft.rfftfreq(len(x), 1 / RATE)
        r.append(X[f > f0].sum() + 1e-12)
    return np.array(r)
def route(src, dest_id, amt, slot=0): return [(307 + 3 * slot, src), (308 + 3 * slot, 5668 + K[dest_id]), (309 + 3 * slot, amt)]
lfo = [(247, 0), (248, 3.0)]      # LFO 1: sine, 3 Hz
check("336 destinations listed: Main FX 1 Mix, Bus 2 FX 10 P6, Swarm, Table EQ", len(ids) == 336 and 543 in K and 4801 in K and 14002 in K and any(r[1] == "Bus 2 FX 10 P6" for r in ids))
# Main FX 1 (slot 0) = Filter Table (frame 0: a low pass at the cutoff); modulating Mix opens and closes the highs of a saw
b = 541
base = ["wt 0 saw", (L.pid(0, L.K["fon"]), 0), (b, 41), (b + 1, 1), (b + 2, 0.0), (b + 3, 0), (b + 4, 0.35)]
a0 = render(base + [(543, 0.5)], tag="plain")
a1 = render(base + [(543, 0.5)] + route(1, 543, 1.0) + lfo, tag="mod")
h0 = hi(a0, 0.5, 1.5); h1 = hi(a1, 0.5, 1.5)
check("Main FX 1 Mix: steady without modulation", h0.std() / h0.mean() < 0.15, "%.2f" % (h0.std() / h0.mean()))
check("Main FX 1 Mix: an LFO moves the high band (a slot 1..10 effect parameter is now a destination)", h1.std() / h1.mean() > 2.0 * h0.std() / h0.mean() + 0.2, "%.2f" % (h1.std() / h1.mean()))
# cutoff (P1) of the same slot
a2 = render(base + [(543, 1.0)] + route(1, 545, 1.0) + lfo, tag="cut"); h2 = hi(a2, 0.5, 1.5)
check("Main FX 1 P1 (Cutoff): an LFO sweeps the filter", h2.std() / h2.mean() > 0.5, "%.2f" % (h2.std() / h2.mean()))
# removing the slot gives the base value back
script = os.path.join(TMP, "un.txt"); out = os.path.join(TMP, "un.f32")
with open(script, "w") as f:
    for c in base + [(543, 1.0)] + route(1, 545, 1.0) + lfo: f.write((c if isinstance(c, str) else "p %d %s" % c) + "\n")
    f.write("run 0.05\non 45 100\nrun 1.0\np 307 0\nrun 1.0\noff 45\nrun 0.3\n")
subprocess.run([args.host, script, out], check=True)
a3 = np.fromfile(out, dtype=np.float32).reshape(-1, 2).astype(np.float64); h3 = hi(a3, 1.5, 2.0); hb = hi(render(base + [(543, 1.0)], tag="plain1"), 0.5, 1.0)
check("removing the slot restores the base value", abs(h3.mean() - hb.mean()) / hb.mean() < 0.3 and h3.std() / h3.mean() < 0.3, "%.3g vs %.3g" % (h3.mean(), hb.mean()))
# Swarm Tilt as destination: more highs while the LFO is positive
sw = ["wt 0 sine", (L.pid(0, L.K["fon"]), 0), (1000, 14), (4800 + 5, 0.0), (4800 + 6, 0.0), (4800 + 1, 1.0)]
s1 = render(sw + route(1, 4806, 1.0) + lfo, tag="swm", note=57); s0 = render(sw, tag="sw0", note=57)
a, bb = hi(s0, 0.4, 1.4, f0=1500), hi(s1, 0.4, 1.4, f0=1500)
check("Swarm Tilt can be modulated", bb.std() / bb.mean() > 2.0 * a.std() / a.mean() + 0.1, "%.2f vs %.2f" % (bb.std() / bb.mean(), a.std() / a.mean()))
print("%d failures" % failures); sys.exit(1 if failures else 0)
