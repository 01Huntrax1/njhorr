#!/usr/bin/env python3
"""Table EQ (FX type 42): 24 bands with one filter table each: flat default = neutral, Amount boosts / cuts around the band centre, Tune moves it, On switch, Range, a loaded table changes the shape, latency 1024.
python3 tools/fx/test_teq.py --host <dsp_host>"""
import argparse, math, os, subprocess, sys, tempfile
import numpy as np
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'osc'))
import layout as L
ap = argparse.ArgumentParser(); ap.add_argument("--host", required=True); args = ap.parse_args()
TMP = tempfile.mkdtemp(prefix="teq"); RATE = 48000; fails = 0
def check(n, ok, x=""):
    global fails; print(("PASS " if ok else "FAIL ") + n + (("  (" + x + ")") if x else "")); fails += (not ok)
def base(slot): return 541 + 10 * slot + (10 if slot >= 10 else 0) + (10 if slot >= 20 else 0)
def render(tag, bands=None, glob=None, fxon=True, mix=1.0):
    sc = os.path.join(TMP, tag + ".txt"); out = os.path.join(TMP, tag + ".f32"); b = base(0)
    vals = dict(enumerate([0.15, 0.903, 0.2, 0.43, 0.5, 0.5])); vals.update(glob or {})
    with open(sc, "w") as f:
        f.write("wt 0 saw\np %d 0\n" % L.pid(0, L.K["fon"]))
        if fxon:
            f.write("p %d 42\np %d 1\np %d %s\np %d 0\n" % (b, b + 1, b + 2, mix, b + 3))
            for i in range(6): f.write("p %d %s\n" % (b + 4 + i, vals[i]))
            for (band, j), v in (bands or {}).items(): f.write("p %d %s\n" % (14000 + 4 * band + j, v))
        f.write("run 0.3\non 45 110\nrun 0.8\noff 45\nrun 0.3\n")
    subprocess.run([args.host, sc, out], check=True)
    return np.fromfile(out, dtype=np.float32).reshape(-1, 2).astype(np.float64)
def seg(w): return w[int(0.6 * RATE):int(1.0 * RATE)]
def band(w, lo, hi):
    w = seg(w); s = np.abs(np.fft.rfft(w[:, 0] * np.hanning(len(w)))) ** 2; f = np.fft.rfftfreq(len(w), 1 / RATE)
    return s[(f >= lo) & (f < hi)].sum() + 1e-18
def db(a, b): return 10 * math.log10(a / b)
def centre(b, lo=0.15, hi=0.903):
    l, h = 20 * 100 ** lo, 2000 * 10 ** hi; return math.exp(math.log(l) + (math.log(h) - math.log(l)) * b / 23)
dry = render("dry", fxon=False)
neu = render("neu")
check("all bands at Amount 0: neutral (within 1 dB)", abs(db(band(neu, 50, 20000), band(dry, 50, 20000))) < 1.0, "%.2f dB" % db(band(neu, 50, 20000), band(dry, 50, 20000)))
b = 12; fc = centre(b)   # about 1.4 kHz
up = render("up", {(b, 2): 1.0})
lo_, hi_ = fc / 1.25, fc * 1.25
gain = db(band(up, lo_, hi_), band(dry, lo_, hi_))
check("band 13 +100 %: boost at its centre about the Range (12 dB, bell)", 6 < gain < 16, "%.1f dB at %.0f Hz" % (gain, fc))
far = db(band(up, 100, 400), band(dry, 100, 400))
check("far away bands unchanged", abs(far) < 1.5, "%.2f dB" % far)
dn = render("dn", {(b, 2): -1.0})
check("band 13 -100 %: cut", db(band(dn, lo_, hi_), band(dry, lo_, hi_)) < -6)
off = render("off", {(b, 2): 1.0, (b, 0): 0})
check("On = 0 switches the band off", abs(db(band(off, lo_, hi_), band(dry, lo_, hi_))) < 1.0)
tu = render("tu", {(b, 2): 1.0, (b, 3): 1.0})     # tune +1 octave: boost moves up
check("Tune +1 octave moves the boost up", db(band(tu, fc * 1.6, fc * 2.5), band(dry, fc * 1.6, fc * 2.5)) > db(band(tu, lo_, hi_), band(dry, lo_, hi_)) + 4)
rg = render("rg", {(b, 2): 1.0}, glob={3: 1.0})
check("Range 24 dB boosts more than 12 dB", db(band(rg, lo_, hi_), band(up, lo_, hi_)) > 4)
wd = render("wd", {(b, 2): 1.0}, glob={2: 1.0})
check("wider bands reach further", db(band(wd, fc * 2.2, fc * 3.0), band(dry, fc * 2.2, fc * 3.0)) > db(band(up, fc * 2.2, fc * 3.0), band(dry, fc * 2.2, fc * 3.0)) + 1.5)
m0 = render("m0", {(b, 2): 1.0}, mix=0.0)
check("Mix 0 is dry", abs(db(band(m0, 50, 20000), band(dry, 50, 20000))) < 0.5)
a, bb = dry[:, 0], neu[:, 0]
cc = np.correlate(bb[int(0.5 * RATE):int(0.9 * RATE)], a[int(0.5 * RATE) - 1300:int(0.9 * RATE) + 1300], 'valid'); lag = int(np.argmax(np.abs(cc))) - 1300
check("latency about 1024 samples", abs(abs(lag) - 1024) <= 4, "lag %d" % lag)
allb = render("allb", {(k, 2): (1.0 if k % 2 else -1.0) for k in range(24)}, glob={5: 1.0})
check("all bands extreme stay finite", np.isfinite(allb).all() and np.abs(allb).max() < 20, "%.2f" % np.abs(allb).max())
sys.exit(1 if fails else 0)
