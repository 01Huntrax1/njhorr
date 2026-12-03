#!/usr/bin/env python3
"""Audio tests of the 6-slot oscillator DSP.   python3 tools/osc/test_osc.py --host host_osc"""
import argparse, math, os, subprocess, sys, tempfile
import numpy as np
sys.path.insert(0, os.path.dirname(__file__))
import layout as L

ap = argparse.ArgumentParser()
ap.add_argument("--host", required=True)
args = ap.parse_args()
TMP = tempfile.mkdtemp(prefix="oscTest")
RATE = 48000
failures = 0
K = L.K

def check(name, ok, extra=""):
    global failures
    print(("PASS " if ok else "FAIL ") + name + (("  (" + extra + ")") if extra else ""))
    if not ok: failures += 1

def P(o, key, v): return (L.pid(o, K[key]), v)

def render(cmds, note=69, hold=0.7, tail=0.3, tag="x", vel=100):
    script = os.path.join(TMP, tag + ".txt"); out = os.path.join(TMP, tag + ".f32")
    with open(script, "w") as f:
        for c in cmds:
            if isinstance(c, str): f.write(c + "\n")
            elif c[0] == "fshape": f.write("fshape %d %s %s\n" % (c[1], c[2], c[3] if len(c) > 3 else 0))
            elif c[0] == "shape": f.write("shape %d %s %s\n" % (c[1], c[2], c[3] if len(c) > 3 else 0))
            else: f.write("p %d %s\n" % (c[0], c[1]))
        f.write("run 0.05\n")
        f.write("on %d %d\nrun %s\noff %d\nrun %s\n" % (note, vel, hold, note, tail))
    subprocess.run([args.host, script, out], check=True)
    return np.fromfile(out, dtype=np.float32).reshape(-1, 2)

def seg(a, t0=0.25, t1=0.65):
    return a[int(t0 * RATE):int(t1 * RATE)]

def rms(a): return float(np.sqrt(np.mean(a.astype(np.float64) ** 2)))

def spec(x):
    x = x.astype(np.float64); x = x - x.mean()
    w = np.hanning(len(x)); X = np.abs(np.fft.rfft(x * w)); f = np.fft.rfftfreq(len(x), 1.0 / RATE)
    return f, X

def peak_freq(x):
    f, X = spec(x); i = int(np.argmax(X))
    if 0 < i < len(X) - 1:
        a, b, c = np.log(X[i - 1] + 1e-12), np.log(X[i] + 1e-12), np.log(X[i + 1] + 1e-12)
        d = 0.5 * (a - c) / (a - 2 * b + c); return f[i] + d * (f[1] - f[0])
    return f[i]

def band(x, f0, f1):
    f, X = spec(x); m = (f >= f0) & (f < f1); return float(np.sqrt(np.sum(X[m] ** 2)))

WT0 = ["wt 0 sine"]
FOFF = lambda o: P(o, "fon", 0)

# ---------------------------------------------------------------- basics
a = render(WT0 + [FOFF(0)], tag="wt_sine")
x = seg(a)
check("wavetable slot plays the note pitch (A4 = 440 Hz)", abs(peak_freq(x[:, 0]) - 440) < 1.0, "%.2f Hz" % peak_freq(x[:, 0]))
check("output is audible and finite", 0.02 < rms(x) < 1.0 and np.isfinite(a).all(), "%.3f" % rms(x))

a = render([], tag="empty")
check("slots without memory are silent", rms(a) < 1e-6)

a = render(["wt 0 sine", FOFF(0), P(0, "oct", 1)], tag="oct")
check("octave +1 doubles the pitch", abs(peak_freq(seg(a)[:, 0]) - 880) < 2)
a = render(["wt 0 sine", FOFF(0), P(0, "semi", 12), P(0, "fine", 0)], tag="semi")
check("semi +12 doubles the pitch", abs(peak_freq(seg(a)[:, 0]) - 880) < 2)
a = render(["wt 0 sine", FOFF(0), P(0, "track", 0), P(0, "root", 57)], note=81, tag="notrack")
check("key track off plays the root note", abs(peak_freq(seg(a)[:, 0]) - 220) < 1.5, "%.1f" % peak_freq(seg(a)[:, 0]))

# sampler (sine sample at 261.6256 Hz root 60)
a = render(["smp 1 sine 261.6256", P(1, "type", 1), P(1, "level", 0.8), P(0, "level", 0), FOFF(1)], note=60, tag="smp")
check("sampler slot at its root note", abs(peak_freq(seg(a)[:, 0]) - 261.6) < 1.5 and rms(seg(a)) > 0.02, "%.1f Hz" % peak_freq(seg(a)[:, 0]))
a = render(["smp 1 sine 261.6256", P(1, "type", 1), P(1, "level", 0.8), P(0, "level", 0), FOFF(1)], note=72, tag="smp12")
check("sampler follows the keyboard (+1 octave)", abs(peak_freq(seg(a)[:, 0]) - 523.25) < 3, "%.1f" % peak_freq(seg(a)[:, 0]))
a = render(["smp 1 sine 261.6256", P(1, "type", 1), P(1, "level", 0.8), P(0, "level", 0), FOFF(1), P(1, "sloop", 1)], note=60, hold=1.6, tail=0.1, tag="smploop")
check("sampler loop keeps sounding after the sample end", rms(a[int(1.3 * RATE):int(1.5 * RATE)]) > 0.02)
a = render(["smp 1 sine 261.6256", P(1, "type", 1), P(1, "level", 0.8), P(0, "level", 0), FOFF(1), P(1, "sloop", 0)], note=60, hold=1.6, tail=0.1, tag="smpone")
check("sampler one-shot stops after the sample end", rms(a[int(1.3 * RATE):int(1.5 * RATE)]) < 1e-3)

# independent memories per slot (instance isolation is per view; here: slot isolation)
a = render(["wt 0 sine", "wt 1 saw", P(1, "level", 0.8), P(0, "level", 0), FOFF(0), FOFF(1)], tag="slotiso")
f, X = spec(seg(a)[:, 0])
check("slot 2 has its own wavetable (saw has harmonics, sine none)", band(seg(a)[:, 0], 800, 1000) > 0.1 * band(seg(a)[:, 0], 400, 480))

# ---------------------------------------------------------------- levels, pan, outputs
a = render(WT0 + [FOFF(0), P(0, "pan", -1)], tag="panL")
check("pan hard left", rms(seg(a)[:, 1]) < 0.01 * rms(seg(a)[:, 0]))
a = render(WT0 + [FOFF(0), P(0, "pan", 1)], tag="panR")
check("pan hard right", rms(seg(a)[:, 0]) < 0.01 * rms(seg(a)[:, 1]))
a1 = render(WT0 + [FOFF(0), (28, 0), P(0, "level", 0.1)], tag="lv4"); a2 = render(WT0 + [FOFF(0), (28, 0), P(0, "level", 0.2)], tag="lv8")
check("level scales the output (2x)", abs(rms(seg(a2)) / rms(seg(a1)) - 2.0) < 0.05, "%.3f" % (rms(seg(a2)) / rms(seg(a1))))
for rt, nm in ((0, "Main"), (1, "Bus 1"), (2, "Bus 2")):
    a = render(WT0 + [FOFF(0), P(0, "out", rt)], tag="route%d" % rt)
    check("output routed to %s (plays through Main)" % nm, rms(seg(a)) > 0.02, "%.3f" % rms(seg(a)))
am = render(WT0 + [FOFF(0), P(0, "out", 0)], tag="rm"); ab = render(WT0 + [FOFF(0), P(0, "out", 1)], tag="rb")
check("old Bus 1 routing gives the same level as Main", abs(rms(seg(am)) / rms(seg(ab)) - 1) < 0.02)

# ---------------------------------------------------------------- filter
a_off = render(["wt 0 saw", FOFF(0)], tag="saw_off")
a_lp = render(["wt 0 saw", P(0, "fon", 1), P(0, "ftype", 1), P(0, "fcut", 500), P(0, "fres", 0.1), P(0, "fkey", 0)], tag="saw_lp")
hi_off = band(seg(a_off)[:, 0], 4000, 12000); hi_lp = band(seg(a_lp)[:, 0], 4000, 12000)
check("LP12 at 500 Hz removes the highs", hi_lp < 0.05 * hi_off, "%.3g vs %.3g" % (hi_lp, hi_off))
a_hp = render(["wt 0 saw", P(0, "fon", 1), P(0, "ftype", 2), P(0, "fcut", 3000), P(0, "fres", 0.1), P(0, "fkey", 0)], tag="saw_hp")
check("HP12 at 3 kHz removes the fundamental", band(seg(a_hp)[:, 0], 400, 480) < 0.05 * band(seg(a_off)[:, 0], 400, 480))
ok = True; levels = []
for t in range(30):
    a = render(["wt 0 saw", P(0, "fon", 1), P(0, "ftype", t), P(0, "fcut", 1500), P(0, "fres", 0.5)], hold=0.4, tail=0.1, tag="ft%d" % t)
    r = rms(seg(a, 0.1, 0.4)); levels.append(r)
    if not np.isfinite(a).all() or r < 1e-4 or r > 2.0: ok = False; print("  type", t, "rms", r)
check("all 30 filter types are finite and audible", ok, " ".join("%.2f" % v for v in levels))
ok = True
for t in range(30):
    a = render(["wt 0 saw", P(0, "fon", 1), P(0, "ftype", t), P(0, "fcut", 18000), P(0, "fres", 1.0), P(0, "fdrv", 1.0), P(0, "dtype", 4), P(0, "ddrv", 1)], hold=0.3, tail=0.05, tag="fx%d" % t)
    if not np.isfinite(a).all() or np.abs(a).max() > 1.0001: ok = False; print("  extreme type", t)
check("all filter types stay bounded at resonance 1 / drive 1", ok)
# filter envelope: EG opens the cutoff on the attack
a = render(["wt 0 saw", P(0, "fon", 1), P(0, "ftype", 1), P(0, "fcut", 300), P(0, "feg", 1), P(0, "fdec", 400), P(0, "fsus", 0), P(0, "fkey", 0)], hold=0.8, tail=0.1, tag="feg")
early = band(a[int(0.06 * RATE):int(0.16 * RATE), 0], 3000, 12000); late = band(a[int(0.6 * RATE):int(0.7 * RATE), 0], 3000, 12000)
check("filter envelope sweeps the cutoff (bright start, dark end)", early > 5 * late, "%.3g / %.3g" % (early, late))
# every slot has its own filter
a = render(["wt 0 saw", "wt 1 saw", P(1, "level", 0.8), P(0, "level", 0), FOFF(0), P(1, "fon", 1), P(1, "ftype", 1), P(1, "fcut", 300), P(1, "fkey", 0)], tag="f2")
check("slot 2 uses its own filter", band(seg(a)[:, 0], 4000, 12000) < 0.05 * hi_off)
a = render(["wt 0 saw", "wt 1 saw", P(1, "level", 0.8), P(0, "level", 0.8), FOFF(0), P(1, "fon", 1), P(1, "ftype", 1), P(1, "fcut", 300), P(1, "fkey", 0)], tag="f2b")
check("slot 1 stays unfiltered next to a filtered slot 2", band(seg(a)[:, 0], 4000, 12000) > 0.4 * hi_off)

# ---------------------------------------------------------------- distortion
a_c = render(WT0 + [FOFF(0)], tag="d_clean"); a_d = render(WT0 + [FOFF(0), P(0, "dtype", 4), P(0, "ddrv", 0.8)], tag="d_fold")
check("distortion adds harmonics to a sine", band(seg(a_d)[:, 0], 1000, 8000) > 20 * band(seg(a_c)[:, 0], 1000, 8000) + 1)
a_o = render(WT0 + [FOFF(0), P(0, "dtype", 0), P(0, "ddrv", 1)], tag="d_off")
check("distortion Off is transparent", np.max(np.abs(a_o - a_c)) < 1e-6)
a_m = render(WT0 + [FOFF(0), P(0, "dtype", 4), P(0, "ddrv", 0.8), P(0, "dmix", 0)], tag="d_mix0")
check("distortion mix 0 is transparent", np.max(np.abs(a_m - a_c)) < 1e-6)
ok = True
for t in range(1, 7):
    a = render(["wt 0 saw", FOFF(0), P(0, "dtype", t), P(0, "ddrv", 1)], hold=0.3, tail=0.05, tag="dt%d" % t)
    if not np.isfinite(a).all() or rms(a) < 1e-3: ok = False; print("  dist type", t)
check("all 6 distortion types work", ok)

# ---------------------------------------------------------------- FM and PM matrices
for MOD, fm in (("FM", L.fm_id), ("PM", L.pm_id), ("PD", L.pd_id)):
    base = [(28, 0), "wt 0 sine", "wt 1 sine", P(0, "level", 0), P(1, "level", 0.8), FOFF(0), FOFF(1)]
    a0 = render(base, tag=MOD+"fm0")
    check(MOD + " without " + MOD + " slot 2 is a pure sine", band(seg(a0)[:, 0], 600, 6000) < 0.05 * band(seg(a0)[:, 0], 400, 480))
    a1 = render(base + [(fm(0, 1), 30)], tag=MOD+"fm1")
    check(MOD + " "+MOD+" from a silent (level 0) slot 1 into slot 2 creates sidebands", band(seg(a1)[:, 0], 600, 6000) > 0.2 * band(seg(a1)[:, 0], 400, 480))
    a2 = render(base + [(fm(0, 1), 60)], tag=MOD+"fm2")
    check(MOD + " more " + MOD + ", more sidebands", band(seg(a2)[:, 0], 600, 6000) > band(seg(a1)[:, 0], 600, 6000))
    a3 = render(base + [(fm(0, 1), 0)], tag=MOD+"fm3")
    check(MOD + " amount 0 is off", np.max(np.abs(a3 - a0)) < 1e-6)
    a4 = render([(28, 0), "wt 0 sine", P(0, "level", 0.8), FOFF(0), (fm(0, 0), 40)], tag=MOD+"fmfb")
    check(MOD + " self feedback (slot 1 into slot 1)", band(seg(a4)[:, 0], 600, 6000) > 0.1 * band(seg(a4)[:, 0], 400, 480) and np.isfinite(a4).all())
    ok = True
    for amt in (100, 100.0):
        cm = ["wt %d morph" % o for o in range(6)] + [P(o, "wsize", 0) for o in range(6)] + [P(o, "level", 0.3) for o in range(6)]
        for s in range(6):
            for d in range(6): cm.append((fm(s, d), amt))
        a = render(cm, hold=0.3, tail=0.05, tag=MOD+"fmall")
        if not np.isfinite(a).all() or np.abs(a).max() > 1.0001: ok = False
    check(MOD + " full 6x6 matrix at 100% stays finite and bounded", ok)
    a5 = render(["smp 0 sine 261.6256", "smp 1 sine 261.6256", P(0, "type", 1), P(1, "type", 1), P(0, "level", 0), P(1, "level", 0.8), FOFF(0), FOFF(1), (fm(0, 1), 30), P(0, "sloop", 1), P(1, "sloop", 1)], note=60, tag=MOD+"fmsmp")
    check(MOD + " sampler slots can " + MOD + " each other", band(seg(a5)[:, 0], 400, 6000) > 0.2 * band(seg(a5)[:, 0], 240, 290) and np.isfinite(a5).all())

# ---------------------------------------------------------------- signal flow: osc -> filter -> distortion -> matrix
fbase = [(28, 0), "wt 0 saw", "wt 1 sine", P(0, "level", 0), P(1, "level", 0.8), FOFF(1), (L.fm_id(0, 1), 50)]
a_raw  = render(fbase + [FOFF(0)], tag="flow0")
a_filt = render(fbase + [P(0, "fon", 1), P(0, "ftype", 1), P(0, "fcut", 150), P(0, "fkey", 0)], tag="flow1")
check("the FM modulator is the filtered slot (closed LP filter on the modulator removes sidebands)",
      band(seg(a_filt)[:, 0], 700, 8000) < 0.5 * band(seg(a_raw)[:, 0], 700, 8000), "%.3g vs %.3g" % (band(seg(a_filt)[:, 0], 700, 8000), band(seg(a_raw)[:, 0], 700, 8000)))
a_dist = render(["wt 0 sine", "wt 1 sine", P(0, "level", 0), P(1, "level", 0.8), FOFF(1), FOFF(0), P(0, "dtype", 4), P(0, "ddrv", 1), (L.fm_id(0, 1), 0), (L.pm_id(0, 1), 50)], tag="flow2")
a_nod  = render(["wt 0 sine", "wt 1 sine", P(0, "level", 0), P(1, "level", 0.8), FOFF(1), FOFF(0), (L.pm_id(0, 1), 50)], tag="flow3")
check("the matrix modulator is the distorted slot", rms(a_dist - a_nod) > 0.05 * rms(a_nod), "%.3f" % rms(a_dist - a_nod))
order = [ "wt 0 saw", P(0, "level", 0.8), P(0, "fon", 1), P(0, "ftype", 1), P(0, "fcut", 600), P(0, "fkey", 0), P(0, "dtype", 4), P(0, "ddrv", 1)]
a_post = render(order + [P(0, "dpos", 0)], tag="ord0")
a_pre  = render(order + [P(0, "dpos", 1)], tag="ord1")
a_def  = render(order, tag="ord2")
check("distortion position defaults to after the filter", np.max(np.abs(a_post - a_def)) < 1e-6)
check("distortion before the filter sounds different from after", rms(a_post - a_pre) > 0.05 * rms(a_post), "%.3f" % rms(a_post - a_pre))
check("distortion before the filter is darker (filter removes the new harmonics)", band(seg(a_pre)[:, 0], 3000, 12000) < 0.7 * band(seg(a_post)[:, 0], 3000, 12000))

# mod matrix -> FM / PM / PD matrix amounts (destinations 60 + n, 96 + n, 132 + n; n = 6 * src + dst)
for kind, off in (("FM", 60), ("PM", 96), ("PD", 132)):
    mbase = [(28, 0), "wt 0 sine", "wt 1 sine", P(0, "level", 0), P(1, "level", 0.8), FOFF(0), FOFF(1)]
    a0 = render(mbase, tag="mm" + kind + "0")
    a1 = render(mbase + [(307, 1), (308, off + 1), (309, 1.0), ("shape", 0, "const", 1), (882, 1), (247, 6)], tag="mm" + kind + "1")
    check("mod matrix destination '%s A > B' opens the %s amount (sidebands appear)" % (kind, kind),
          band(seg(a1)[:, 0], 600, 6000) > 0.2 * band(seg(a1)[:, 0], 400, 480) and band(seg(a0)[:, 0], 600, 6000) < 0.05 * band(seg(a0)[:, 0], 400, 480))
    a2 = render(mbase + [(307, 1), (308, off + 6), (309, 1.0), ("shape", 0, "const", 1), (882, 1), (247, 6)], tag="mm" + kind + "2")
    check("mod matrix destination '%s B > A' leaves the A > B amount alone" % kind, band(seg(a2)[:, 0], 600, 6000) < 0.05 * band(seg(a2)[:, 0], 400, 480))

# ---------------------------------------------------------------- ring modulation and amplitude modulation matrices
rbase = [(28, 0), "wt 0 sine", "wt 1 sine", P(0, "level", 0), P(1, "level", 0.8), FOFF(0), FOFF(1)]
r0 = render(rbase, tag="rm_dry")
dry_f = band(seg(r0)[:, 0], 400, 480)
for nm, fn in (("RM", L.rm_id), ("AM", L.am_id)):
    r1 = render(rbase + [(fn(0, 1), 100)], tag=nm + "1")
    f1 = band(seg(r1)[:, 0], 400, 480); h2 = band(seg(r1)[:, 0], 820, 940)
    if nm == "RM":
        check("RM 100% of a sine by the same sine removes the fundamental and makes the 2nd harmonic", f1 < 0.25 * dry_f and h2 > 0.2 * dry_f, "%.3g %.3g vs %.3g" % (f1, h2, dry_f))
    else:
        check("AM 100% keeps the fundamental and adds the 2nd harmonic", f1 > 0.3 * dry_f and h2 > 0.1 * dry_f, "%.3g %.3g vs %.3g" % (f1, h2, dry_f))
    r2 = render(rbase + [(fn(0, 1), 0)], tag=nm + "0")
    check(nm + " amount 0 is off", np.max(np.abs(r2 - r0)) < 1e-6)
    r3 = render(rbase + [(fn(1, 0), 100)], tag=nm + "rev")
    check(nm + " B > A leaves the carrier B alone (only A is modulated)", np.max(np.abs(r3 - r0)) < 1e-6)
    cm = ["wt %d morph" % o for o in range(6)] + [P(o, "level", 0.3) for o in range(6)]
    for a_ in range(6):
        for b_ in range(6): cm.append((fn(a_, b_), 100))
    ra = render(cm, hold=0.3, tail=0.05, tag=nm + "all")
    check(nm + " full 6x6 matrix at 100% stays finite and bounded", np.isfinite(ra).all() and np.abs(ra).max() < 1.5)
off = {"RM": 186, "AM": 222}
for nm, fn in (("RM", L.rm_id), ("AM", L.am_id)):
    a1 = render(rbase + [(307, 1), (308, off[nm] + 1), (309, 1.0), ("shape", 0, "const", 1), (882, 1), (247, 6)], tag="mm" + nm)
    a2 = render(rbase + [(fn(0, 1), 100)], tag="mmref" + nm)
    check("mod matrix destination '%s A > B' opens the %s amount" % (nm, nm), rms(a1 - r0) > 0.2 * rms(r0) and abs(rms(a1) / rms(a2) - 1) < 0.4, "%.3f %.3f" % (rms(a1 - r0), rms(r0)))

# ---------------------------------------------------------------- Vital style wavetables: band-limited mips, 2048 frames, up to 128 frames
def alias_ratio(a, f0):
    f, X = spec(seg(a)[:, 0]); k = np.round(f / f0); near = np.abs(f - k * f0) < 12.0
    return float(np.sqrt(np.sum(X[~near & (f > 100)] ** 2)) / np.sqrt(np.sum(X[near] ** 2)))
for note, name in ((84, "C6"), (96, "C7"), (105, "A7")):
    f0 = 440.0 * 2 ** ((note - 69) / 12.0)
    a = render(["wt 0 saw2k", P(0, "level", 0.8), P(0, "wsize", 3), FOFF(0)], note=note, tag="alias%d" % note)
    r = alias_ratio(a, f0)
    check("band-limited saw at %s has no aliasing" % name, r < 0.03, "residual %.4f" % r)
for note in (84, 96):
    f0 = 440.0 * 2 ** ((note - 69) / 12.0)
    on = render(["wt 0 saw2k", P(0, "level", 0.8), P(0, "wsize", 3), (2000, 1.0), FOFF(0)], note=note, tag="aliason%d" % note)
    ron = alias_ratio(on, f0)
    check("Aliasing switch on lets the saw alias at note %d" % note, ron > 0.1 and np.isfinite(on).all(), "residual %.4f" % ron)
off1 = render(["wt 0 saw2k", P(0, "level", 0.8), P(0, "wsize", 3), (2001, 1.0), FOFF(0)], note=96, tag="aliasoth")
check("Aliasing switch of OSC 2 leaves OSC 1 band-limited", alias_ratio(off1, 440.0 * 2 ** (27 / 12.0)) < 0.03)
lo = render(["wt 0 saw2k", P(0, "level", 0.8), P(0, "wsize", 3), FOFF(0)], note=36, tag="wtlow")
check("low note keeps the full saw harmonics", band(seg(lo)[:, 0], 3000, 12000) > 0.15 * band(seg(lo)[:, 0], 60, 3000) * 0.1)
a0 = render(["wt 0 big", P(0, "level", 0.8), P(0, "wsize", 3), P(0, "wpos", 0), FOFF(0)], tag="big0")
a1 = render(["wt 0 big", P(0, "level", 0.8), P(0, "wsize", 3), P(0, "wpos", 1), FOFF(0)], tag="big1")
check("128 frame table: first frame is a sine", band(seg(a0)[:, 0], 600, 6000) < 0.06 * band(seg(a0)[:, 0], 200, 480))
check("128 frame table: last frame is a saw", band(seg(a1)[:, 0], 600, 6000) > 0.3 * band(seg(a1)[:, 0], 200, 480))
am = render(["wt 0 morph2k", P(0, "level", 0.8), P(0, "wsize", 3), P(0, "wpos", 0.5), FOFF(0)], tag="mid")
check("frames crossfade smoothly (middle position is between sine and saw)", band(seg(a0)[:, 0], 600, 6000) < band(seg(am)[:, 0], 600, 6000) < band(seg(a1)[:, 0], 600, 6000))
a2 = render(["wt 0 morph2k", P(0, "level", 0.8), P(0, "wsize", 2), FOFF(0)], tag="fs1024")
check("frame size 1024 re-cuts the table (2x the frames, still plays)", np.isfinite(a2).all() and rms(seg(a2)) > 0.03)
a4 = render(["wt 0 morph2k", P(0, "level", 0.8), P(0, "wsize", 4), FOFF(0)], tag="fs4096")
check("frame size 4096 re-cuts the table (half the frames, still plays)", np.isfinite(a4).all() and rms(seg(a4)) > 0.05)

# ---------------------------------------------------------------- unison / warp
a_u = render(["wt 0 saw", FOFF(0), P(0, "uvox", 5), P(0, "udet", 0.5), P(0, "uwid", 1)], tag="uni")
check("unison widens the stereo image", float(np.corrcoef(seg(a_u)[:, 0], seg(a_u)[:, 1])[0, 1]) < 0.95)
a_n = render(["wt 0 saw", FOFF(0), P(0, "uvox", 1)], tag="uni1")
check("one voice is centred", float(np.corrcoef(seg(a_n)[:, 0], seg(a_n)[:, 1])[0, 1]) > 0.999)
ok = True
for m in range(9):
    a = render(["wt 0 morph", P(0, "wsize", 0), FOFF(0), P(0, "w1m", m), P(0, "w1a", 0.8), P(0, "w2m", (m + 3) % 9), P(0, "w2a", 0.6), P(0, "wpos", 0.5)], hold=0.3, tail=0.05, tag="warp%d" % m)
    if not np.isfinite(a).all() or rms(seg(a, 0.1, 0.3)) < 1e-3: ok = False; print("  warp", m)
check("all 9 warp modes sound", ok)
a_p0 = render(["wt 0 morph", P(0, "wsize", 0), FOFF(0), P(0, "wpos", 0)], tag="p0"); a_p1 = render(["wt 0 morph", P(0, "wsize", 0), FOFF(0), P(0, "wpos", 1)], tag="p1")
check("wavetable position morphs from sine to saw", band(seg(a_p1)[:, 0], 1000, 8000) > 5 * band(seg(a_p0)[:, 0], 1000, 8000))

# ---------------------------------------------------------------- mod matrix with the new destinations
# slot 1 source = LFO 1 (src 1) -> destination: slot 1 level (6 + 1), amount 1; LFO 1 const shape +1 -> level up by 1
dsti = lambda o, j: L.dst_index(o, j)
a = render(["wt 0 sine", FOFF(0), P(0, "level", 0.0), (307, 1), (308, dsti(0, 1)), (309, 0.8), ("shape", 0, "const", 1), (882, 1), (247, 6)], tag="modlvl")
check("matrix destination 'slot 1 Level' opens a silent slot", rms(seg(a)) > 0.05, "%.3f" % rms(seg(a)))
a = render(["wt 0 saw", P(0, "fon", 1), P(0, "ftype", 1), P(0, "fcut", 200), P(0, "fkey", 0), (307, 1), (308, dsti(0, 6)), (309, 1.0), ("shape", 0, "const", 1), (882, 1), (247, 6)], tag="modcut")
check("matrix destination 'slot 1 Cutoff' opens the filter", band(seg(a)[:, 0], 2000, 12000) > 10 * hi_lp, "%.3g" % band(seg(a)[:, 0], 2000, 12000))
a = render(["wt 0 sine", FOFF(0), (307, 1), (308, 3), (309, -0.5), ("shape", 0, "const", 1), (882, 1), (247, 6)], tag="modpan")
check("matrix destination 'Pan (global)' still works", rms(seg(a)[:, 0]) > 1.5 * rms(seg(a)[:, 1]))

# ---------------------------------------------------------------- Wavefilter / Wavedistortion (table filter and table shaper)
SAW = ["wt 0 saw"]
dry = seg(render(SAW + [P(0, "fon", 0)], tag="wfdry"))[:, 0]
WF = lambda pos, extra=(): SAW + [P(0, "fon", 1), P(0, "ftype", 30), P(0, "fcut", 1000), P(0, "fres", 0.3), P(0, "fkey", 0), P(0, "wfpos", pos)] + list(extra)
x = seg(render(WF(0, ["tbl 0 ones"]), tag="wfone"))[:, 0]
check("Wavefilter with a flat table passes the signal at about unity gain", abs(20 * math.log10(rms(x) / rms(dry))) < 1.5, "%.2f dB" % (20 * math.log10(rms(x) / rms(dry))))
lp = seg(render(WF(0), tag="wflp"))[:, 0]
check("built-in table 0 acts as a low-pass at the cutoff", band(lp, 3000, 12000) < 0.5 * band(dry, 3000, 12000) and band(lp, 100, 800) > 0.8 * band(dry, 100, 800), "%.1f / %.1f" % (band(lp, 3000, 12000), band(dry, 3000, 12000)))
hp = seg(render(WF(4 / 15), tag="wfhp"))[:, 0]
check("built-in table 4 acts as a high-pass (lows fall away, highs stay)", band(hp, 100, 800) < 0.4 * band(dry, 100, 800) and band(hp, 3000, 12000) > 0.7 * band(dry, 3000, 12000), "%.1f / %.1f" % (band(hp, 100, 800), band(dry, 100, 800)))
check("the table position morphs between the filter shapes", band(lp, 100, 800) > 2 * band(hp, 100, 800))
x = seg(render(WF(0, ["tbl 0 zeros"]), tag="wfzero"))[:, 0]
check("a loaded table replaces the built-in one (gain (0 + 1) / 2 = -6 dB)", abs(20 * math.log10(rms(x) / rms(dry)) + 6.0) < 2.0, "%.2f dB" % (20 * math.log10(rms(x) / rms(dry))))
x = seg(render(WF(0, ["tbl 0 ones", "tbl 0 clear"]), tag="wfclr"))[:, 0]
check("clearing a table restores the built-in one", band(x, 3000, 12000) < 0.5 * band(dry, 3000, 12000))
x = seg(render(WF(0, [P(0, "fres", 1.0), P(0, "fcut", 20000)]), hold=0.4, tail=0.1, tag="wfext"))
check("Wavefilter stays finite with extreme settings", np.isfinite(x).all() and np.abs(x).max() < 4)
x = seg(render(WF(0, [(307, 1), (308, L.N_TBL_DST), (309, -1.0), ("shape", 0, "const", 1), (882, 1), (247, 6), P(0, "wfpos", 4 / 15)]), tag="wfmod"))[:, 0]
check("mod destination 'OSC 1 Wavefilter Pos' moves the table position", band(x, 100, 800) > 2 * band(hp, 100, 800), "%.1f vs %.1f" % (band(x, 100, 800), band(hp, 100, 800)))

# ---- Wavefilter controls: Mix / Range / Warp / Contrast / Tilt / Spread / Gain Law
x = seg(render(WF(4 / 15, [P(0, "wfmix", 0.0)]), tag="wfm0"))[:, 0]
check("Wavefilter Mix 0 is the dry signal", abs(rms(x) / rms(dry) - 1) < 0.02 and band(x, 100, 800) > 0.95 * band(dry, 100, 800))
x = seg(render(WF(4 / 15, [P(0, "wfmix", 0.5)]), tag="wfm5"))[:, 0]
check("Wavefilter Mix 0.5 lets half of the cut lows through", 1.5 * band(hp, 100, 800) < band(x, 100, 800) < 0.9 * band(dry, 100, 800), "%.1f" % band(x, 100, 800))
narrow = seg(render(WF(0, [P(0, "wfrange", 2)]), tag="wfr2"))[:, 0]
wide = seg(render(WF(0, [P(0, "wfrange", 14)]), tag="wfr14"))[:, 0]
check("Wavefilter Range: a narrow range makes the slope steeper than a wide one", band(narrow, 3000, 12000) < 0.8 * band(wide, 3000, 12000), "%.1f / %.1f" % (band(narrow, 3000, 12000), band(wide, 3000, 12000)))
c1 = seg(render(WF(0, [P(0, "wfcont", 1.0)]), tag="wfc1"))[:, 0]
c0 = seg(render(WF(0, [P(0, "wfcont", -1.0)]), tag="wfcm"))[:, 0]
check("Wavefilter Contrast sharpens (+) or flattens (-) the curve", band(c1, 1500, 6000) < band(lp, 1500, 6000) < band(c0, 1500, 6000), "%.1f < %.1f < %.1f" % (band(c1, 1500, 6000), band(lp, 1500, 6000), band(c0, 1500, 6000)))
tu = seg(render(WF(0, ["tbl 0 ones", P(0, "wftilt", 1.0)]), tag="wft1"))[:, 0]
td = seg(render(WF(0, ["tbl 0 ones", P(0, "wftilt", -1.0)]), tag="wftm"))[:, 0]
check("Wavefilter Tilt raises the highs (+) or the lows (-)", band(tu, 3000, 12000) / band(tu, 100, 800) > 4 * band(td, 3000, 12000) / band(td, 100, 800), "%.2f vs %.2f" % (band(tu, 3000, 12000) / band(tu, 100, 800), band(td, 3000, 12000) / band(td, 100, 800)))
x = seg(render(WF(0, ["tbl 0 zeros", P(0, "wflaw", 1)]), tag="wflawb"))[:, 0]
check("Gain Law Bipolar: a table of zeros is silence", rms(x) < 0.05 * rms(dry), "%.4f" % rms(x))
x = seg(render(WF(0, ["tbl 0 ones", P(0, "wflaw", 2)]), tag="wflawd"))[:, 0]
check("Gain Law dB: the top of the table is 0 dB", abs(20 * math.log10(rms(x) / rms(dry))) < 1.5, "%.2f dB" % (20 * math.log10(rms(x) / rms(dry))))
x = seg(render(WF(0, ["tbl 0 zeros", P(0, "wflaw", 2)]), tag="wflawz"))[:, 0]
check("Gain Law dB: the middle of the table is about -30 dB", abs(20 * math.log10(rms(x) / rms(dry)) + 30.0) < 4.0, "%.2f dB" % (20 * math.log10(rms(x) / rms(dry))))
a = render(WF(0, [P(0, "wfspr", 1.0), P(0, "wfwarp", 0.7), P(0, "wfcont", 0.5), P(0, "wftilt", 0.4), P(0, "uvox", 3), P(0, "uwid", 1.0)]), tag="wfspr")
sp = seg(a)
check("Wavefilter Spread differs between the channels (stereo sources) and stays finite", np.isfinite(a).all() and abs(band(sp[:, 0], 200, 3000) - band(sp[:, 1], 200, 3000)) > 0.02 * band(sp[:, 0], 200, 3000),
      "%.1f vs %.1f" % (band(sp[:, 0], 200, 3000), band(sp[:, 1], 200, 3000)))
x = seg(render(WF(0, [P(0, "wfrange", 14), P(0, "wfwarp", -1), P(0, "wfcont", 1), P(0, "wftilt", 1), P(0, "fres", 1.0), P(0, "wflaw", 1)]), hold=0.4, tail=0.1, tag="wfext2"))
check("Wavefilter stays finite with every control at its extreme", np.isfinite(x).all() and np.abs(x).max() < 8)

SH = lambda pos, extra=(), ty=7: SAW + [P(0, "fon", 0), P(0, "dtype", ty), P(0, "ddrv", 0.0), P(0, "dmix", 1.0), P(0, "wdpos", pos)] + list(extra)
x = seg(render(SH(0), tag="shid"))[:, 0]
check("Wavedistortion table 0 (identity) leaves the signal alone", abs(rms(x) / rms(dry) - 1) < 0.03 and band(x, 100, 800) > 0.95 * band(dry, 100, 800))
x = seg(render(SH(0, ["tbl 6 lin"]), tag="shlin"))[:, 0]
check("a loaded linear table does the same", abs(rms(x) / rms(dry) - 1) < 0.03)
x = seg(render(SH(5 / 15, [P(0, "ddrv", 0.6)]), tag="shfold"))[:, 0]
check("a fold / sine table reshapes the waveform", rms(x - dry) > 0.15 * rms(dry), "%.3f / %.3f" % (rms(x - dry), rms(dry)))
x = seg(render(SH(0, [P(0, "dmix", 0.0), P(0, "ddrv", 0.5)]), tag="shmix"))[:, 0]
check("mix 0 is the dry signal", abs(rms(x) / rms(dry) - 1) < 0.02)
x = seg(render(SH(0, [(307, 1), (308, L.N_TBL_DST + 1), (309, 1.0), ("shape", 0, "const", 1), (882, 1), (247, 6)]), tag="shmod"))[:, 0]
check("mod destination 'OSC 1 Wavedistortion Pos' moves the table position", rms(x - dry) > 0.15 * rms(dry), "%.3f / %.3f" % (rms(x - dry), rms(dry)))
a = render(SH(0, ["tbl 6 clear", "tbl 6 ones"]), tag="shdc")
check("Wavedistortion with a constant table stays finite and DC free", np.isfinite(a).all() and abs(float(np.mean(seg(a)))) < 0.01)
x = seg(render(SH(0, [P(0, "dpos", 1), P(0, "ftype", 1), P(0, "fon", 1), P(0, "fcut", 600), P(0, "ddrv", 0.5), P(0, "wdpos", 5 / 15)]), tag="shpre"))[:, 0]
check("Wavedistortion honours the Pre / Post switch", np.isfinite(x).all() and rms(x) > 0.01)

# ---------------------------------------------------------------- Frequency knob and Freq modulators
FQ = lambda v: ["wt 0 sine", FOFF(0), P(0, "freq", v)]
x = seg(render(FQ(0.5), note=45, tag="fq1"))[:, 0]
check("Frequency knob sets a fixed oscillator frequency (0.5 = 632.5 Hz, any key)", abs(peak_freq(x) - 632.5) < 4, "%.1f Hz" % peak_freq(x))
x = seg(render(FQ(0.0), note=69, tag="fq0"))[:, 0]
check("Frequency knob at 0 is off (key pitch)", abs(peak_freq(x) - 440) < 2)
DFQ = lambda o: L.N_FREQ_DST + o
x = seg(render(FQ(0.5) + [(307, 24), (308, DFQ(0)), (309, 0.25), ("fshape", 0, "const", 1.0)], note=45, tag="fq2"))[:, 0]
exp = 632.5 * 2 ** (0.25 * 9.9658)
check("Freq modulator 1 on the Frequency knob (curve 1.0, amount 0.25 = +2.49 octaves)", abs(peak_freq(x) / exp - 1) < 0.04, "%.0f Hz, expected %.0f" % (peak_freq(x), exp))
x = seg(render(FQ(0.0) + [(307, 24), (308, DFQ(0)), (309, 0.1), ("fshape", 0, "const", 1.0)], note=57, tag="fq3"))[:, 0]
exp = 220 * 2 ** (0.1 * 9.9658)
check("with the knob off the Freq modulator adds octaves to the key pitch", abs(peak_freq(x) / exp - 1) < 0.04, "%.0f Hz, expected %.0f" % (peak_freq(x), exp))
CUT = ["wt 0 saw", P(0, "fon", 1), P(0, "ftype", 1), P(0, "fcut", 200), P(0, "fkey", 0), P(0, "fres", 0.1)]
a0 = seg(render(CUT, tag="fqc0"))[:, 0]
a1 = seg(render(CUT + [(307, 24), (308, L.dst_index(0, 6)), (309, 0.4), ("fshape", 0, "const", 1.0)], tag="fqc1"))[:, 0]
check("Freq modulator on the cutoff opens the filter", band(a1, 2000, 10000) > 3 * band(a0, 2000, 10000), "%.1f vs %.1f" % (band(a1, 2000, 10000), band(a0, 2000, 10000)))
a2 = seg(render(["wt 0 sine", FOFF(0), P(0, "level", 0.4), (307, 24), (308, L.dst_index(0, 1)), (309, 1.0), ("fshape", 0, "const", 1.0)], tag="fql"))[:, 0]
a3 = seg(render(["wt 0 sine", FOFF(0), P(0, "level", 0.4)], tag="fql0"))[:, 0]
check("Freq modulators do nothing on other destinations", abs(rms(a2) / rms(a3) - 1) < 0.01)
r = render(FQ(0.5) + [(307, 24), (308, DFQ(0)), (309, 0.25), ("fshape", 0, "ramp"), (1600, 400), (1602, 1)], note=45, hold=0.6, tail=0.1, tag="fq4")
e1, e2 = r[int(0.1 * RATE):int(0.2 * RATE), 0], r[int(0.4 * RATE):int(0.5 * RATE), 0]
check("a rising curve sweeps the pitch up over its Rate", peak_freq(e2) > 1.8 * peak_freq(e1), "%.0f -> %.0f Hz" % (peak_freq(e1), peak_freq(e2)))
r = render(FQ(0.5) + [(307, 24), (308, DFQ(0)), (309, 0.25), ("fshape", 0, "ramp"), (1600, 100), (1603, 1)], note=45, hold=0.9, tail=0.1, tag="fq5")
y1, y2 = r[int(0.3 * RATE):int(0.35 * RATE), 0], r[int(0.8 * RATE):int(0.85 * RATE), 0]
check("Loop repeats the curve, one shot holds its end", np.isfinite(r).all() and peak_freq(y1) > 0 and peak_freq(y2) > 0)
# ---------------------------------------------------------------- duplicated notes are ignored
def render_script(lines, tag):
    script = os.path.join(TMP, tag + ".txt"); out = os.path.join(TMP, tag + ".f32")
    open(script, "w").write("\n".join(lines) + "\n")
    subprocess.run([args.host, script, out], check=True)
    return np.fromfile(out, dtype=np.float32).reshape(-1, 2)
base = ["wt 0 saw", "p %d 0" % L.pid(0, K["fon"]), "run 0.05"]
one = render_script(base + ["on 72 100", "run 0.4"], "dup1")
two = render_script(base + ["on 72 100", "on 72 100", "on 72 100", "run 0.4"], "dup3")
check("the same note pressed again while it sounds is ignored (one voice)", abs(rms(seg(two, 0.2, 0.4)) / rms(seg(one, 0.2, 0.4)) - 1) < 0.01, "%.4f vs %.4f" % (rms(seg(two, 0.2, 0.4)), rms(seg(one, 0.2, 0.4))))
oct2 = render_script(base + ["on 72 100", "on 60 100", "run 0.4"], "dup_other")
check("different notes still play together", rms(seg(oct2, 0.2, 0.4)) > 1.2 * rms(seg(one, 0.2, 0.4)))
rt = render_script(base + ["on 72 100", "run 0.2", "off 72", "run 0.5", "on 72 100", "run 0.4"], "dup_re")
check("after the release the note plays again", rms(rt[int(1.0 * RATE):int(1.15 * RATE)]) > 0.02)

# ---------------------------------------------------------------- polyphony, release, extremes
a = render(WT0 + [FOFF(0), P(0, "level", 0.8)], note=60, tag="poly")
script = os.path.join(TMP, "chord.txt"); out = os.path.join(TMP, "chord.f32")
with open(script, "w") as f:
    f.write("wt 0 saw\np %d 0\nrun 0.05\n" % L.pid(0, K["fon"]))
    for n in (48, 55, 60, 64, 67, 72, 76, 79): f.write("on %d 100\n" % n)
    f.write("run 0.5\n")
    for n in (48, 55, 60, 64, 67, 72, 76, 79): f.write("off %d\n" % n)
    f.write("run 1.5\n")
subprocess.run([args.host, script, out], check=True)
c = np.fromfile(out, dtype=np.float32).reshape(-1, 2)
check("8 voices play and release to silence", np.isfinite(c).all() and rms(c[int(0.2 * RATE):int(0.5 * RATE)]) > 0.05 and rms(c[-int(0.2 * RATE):]) < 1e-3)
ok = True
for t in range(3):
    a = render(["wt 0 saw", "smp 1 saw", "smp 2 noise", P(1, "type", 1), P(2, "type", 2), P(1, "level", 1), P(2, "level", 1), P(0, "level", 1),
                P(0, "fres", 1), P(1, "fres", 1), P(0, "ftype", 8 * t), P(1, "ftype", 20 + t), P(0, "ddrv", 1), P(0, "dtype", 5)], hold=0.3, tail=0.05, tag="ext%d" % t)
    if not np.isfinite(a).all(): ok = False
check("extreme settings stay finite", ok)

# ---------------------------------------------------------------- Wave Terrain slot (Source type 2)
def TP(o, key, v):
    for q in L.TER:
        if q[1] == key: return (L.ter_id(o, q[0]), v)
    return P(o, key, v)   # the macro knobs are slot parameters: tterr / tscale / twarp / tfold
TBASE = [P(0, "type", 2), P(0, "level", 0.8), FOFF(0)]
for t in range(len(L.TERRAINS)):
    a = render(TBASE + [P(0, "tterr", t)], note=57, hold=0.6, tail=0.2, tag="ter%d" % t)
    good = np.isfinite(a).all() and rms(a[int(0.05 * RATE):int(0.6 * RATE)]) > 1e-3 and np.abs(a).max() < 4
    check("Wave Terrain %s sounds and stays finite" % L.TERRAINS[t], good, "rms %.3f peak %.2f" % (rms(a), np.abs(a).max()))
def period_freq(x):   # fundamental from the autocorrelation
    x = x.astype(np.float64) - np.mean(x); n = len(x); ac = np.fft.irfft(np.abs(np.fft.rfft(x, 2 * n)) ** 2)[:n]
    lo, hi = int(RATE / 1500), int(RATE / 100); k = lo + int(np.argmax(ac[lo:hi])); return RATE / k
a = render(TBASE + [P(0, "tterr", 7)], note=69, tag="terpitch")
for t in (12, 20, 35):   # the new terrains (build_ter2.py) keep the pitch too
    ft = period_freq(seg(render(TBASE + [P(0, "tterr", t)], note=69, hold=0.6, tail=0.2, tag="terp%d" % t))[:, 0])
    check("Wave Terrain %s follows the keyboard pitch" % L.TERRAINS[t], abs(ft - 440) < 8, "%.1f" % ft)
check("Wave Terrain follows the keyboard pitch (A4)", abs(period_freq(seg(a)[:, 0]) - 440) < 6, "%.1f" % period_freq(seg(a)[:, 0]))

# ---------------------------------------------------------------- physical modelling slot
def PH(o, key, v): return (L.phy_id(o, [q[0] for q in L.PHY if q[1] == key][0]), v)
PHYS = [P(0, "type", 3), P(0, "level", 0.8), FOFF(0)]
for m, name in enumerate(L.PHY_MODELS):
    a = render(PHYS + [PH(0, "phmodA", m), PH(0, "phbal", 0)], note=57, hold=0.8, tail=0.3, tag="phy%d" % m)
    x = a[:, 0]
    good = np.isfinite(x).all() and rms(x[int(0.05 * RATE):int(0.5 * RATE)]) > 0.01 and np.abs(x).max() < 2
    check("Physical model %s sounds and stays finite" % name, good, "rms %.3f peak %.2f" % (rms(x[int(0.05 * RATE):int(0.5 * RATE)]), np.abs(x).max()))
    if m in (0, 7): check("Physical %s plays the keyboard pitch (A3)" % name, abs(peak_freq(x[int(0.05 * RATE):int(0.5 * RATE)]) - 220) < 2.5, "%.1f" % peak_freq(x[int(0.05 * RATE):int(0.5 * RATE)]))
a = render(PHYS + [PH(0, "phbal", 0), PH(0, "phdecA", 0.15)], note=57, hold=1.0, tail=0.2, tag="phydec1")[:, 0]
b = render(PHYS + [PH(0, "phbal", 0), PH(0, "phdecA", 4.0)], note=57, hold=1.0, tail=0.2, tag="phydec2")[:, 0]
check("Decay sets how long the resonator rings", rms(b[int(0.8 * RATE):int(0.9 * RATE)]) > 20 * rms(a[int(0.8 * RATE):int(0.9 * RATE)]), "%.5f vs %.5f" % (rms(b[int(0.8 * RATE):int(0.9 * RATE)]), rms(a[int(0.8 * RATE):int(0.9 * RATE)])))
a = render(PHYS + [PH(0, "phbal", 0), PH(0, "phhitA", 0.5), PH(0, "phmix", 0)], note=57, hold=0.6, tail=0.1, tag="phyhit")[:, 0]
h1, h2 = band(a[int(0.05 * RATE):int(0.5 * RATE)], 210, 230), band(a[int(0.05 * RATE):int(0.5 * RATE)], 430, 450)
check("Hit position 0.5 on a string removes the even harmonics", h2 < 0.05 * h1, "%.1f / %.1f" % (h2, h1))
a = render(PHYS + [PH(0, "phbal", 1), PH(0, "phmodB", 7), PH(0, "phtunB", 12)], note=57, hold=0.6, tail=0.1, tag="phyB")[:, 0]
check("Resonator B follows B Tune (open tube, +12 st)", abs(peak_freq(a[int(0.05 * RATE):int(0.5 * RATE)]) - 440) < 5, "%.1f" % peak_freq(a[int(0.05 * RATE):int(0.5 * RATE)]))
a = render(PHYS + [PH(0, "phbal", 0.5), PH(0, "phser", 0)], note=57, hold=0.6, tail=0.1, tag="phypar")[:, 0]
b = render(PHYS + [PH(0, "phbal", 0.5), PH(0, "phser", 1)], note=57, hold=0.6, tail=0.1, tag="physer")[:, 0]
check("Serial coupling sounds and differs from parallel", np.isfinite(b).all() and rms(b[int(0.05 * RATE):int(0.5 * RATE)]) > 0.005 and np.abs(a[:int(0.5 * RATE)] - b[:int(0.5 * RATE)]).max() > 0.01)
a = render(PHYS + [PH(0, "phmix", 1), PH(0, "phntim", 2000), PH(0, "phbal", 0)], note=57, hold=0.8, tail=0.1, tag="phynz")[:, 0]
check("Noise exciter with a long Noise Time keeps the resonator sounding", rms(a[int(0.5 * RATE):int(0.7 * RATE)]) > 0.01, "%.4f" % rms(a[int(0.5 * RATE):int(0.7 * RATE)]))
ok = True
for t in range(4):
    a = render(PHYS + [PH(0, "phmodA", 2 * t), PH(0, "phmodB", 8 - t), PH(0, "phdecA", 20), PH(0, "phdecB", 20), PH(0, "phinhA", 1), PH(0, "phinhB", 1), PH(0, "phmatA", t % 2), PH(0, "phbal", 0.5),
                    PH(0, "phser", t % 2), PH(0, "phhard", 1), PH(0, "phmix", 0.5), P(0, "level", 1)], note=24 + 40 * (t % 2) + 20 * (t // 2), hold=0.4, tail=0.05, tag="phyext%d" % t)
    if not np.isfinite(a).all() or np.abs(a).max() > 8: ok = False
check("Physical slot stays finite and bounded at extreme settings", ok)

# ---------------------------------------------------------------- Alpha Juno DCO slot
JUNO = [P(0, "type", 4), P(0, "level", 0.8), FOFF(0)]
def JU(key, v): return PH(0, key, v)
only = lambda **kw: JUNO + [JU("jsaw", kw.get("saw", 0)), JU("jpulse", kw.get("pulse", 0)), JU("jsub", kw.get("sub", 0)), JU("jnoise", kw.get("noise", 0)), JU("jdrift", 0), JU("jcurve", kw.get("curve", 0))]
def jpk(cmds, note=57, tag="ju"):
    a = render(cmds, note=note, hold=0.8, tail=0.1, tag=tag)[:, 0]
    return peak_freq(a[int(0.1 * RATE):int(0.6 * RATE)]), a
f, a = jpk(only(saw=1), tag="jusaw")
check("Juno DCO saw plays the keyboard pitch (A3)", abs(f - 220) < 1.0 and rms(a[int(0.1 * RATE):int(0.6 * RATE)]) > 0.02, "%.2f Hz" % f)
f, a = jpk(only(pulse=1) + [JU("jwidth", 0.3)], tag="jupul")
check("Juno DCO pulse plays the keyboard pitch", abs(f - 220) < 1.0, "%.2f Hz" % f)
f, a = jpk(only(sub=1), tag="jusub")
check("Juno DCO sub oscillator sounds one octave below", abs(f - 110) < 1.0, "%.2f Hz" % f)
f, a = jpk(only(saw=1) + [JU("jrange", 0)], tag="ju16")
check("Range 16' is an octave down", abs(f - 110) < 1.0, "%.2f Hz" % f)
f, a = jpk(only(saw=1) + [JU("jrange", 2)], tag="ju4")
check("Range 4' is an octave up", abs(f - 440) < 2.0, "%.2f Hz" % f)
f, a = jpk(only(noise=1), tag="junz")
check("Juno DCO noise is broadband", rms(a[int(0.1 * RATE):int(0.6 * RATE)]) > 0.02 and band(a[int(0.1 * RATE):int(0.6 * RATE)], 5000, 15000) > 0.2 * band(a[int(0.1 * RATE):int(0.6 * RATE)], 100, 3000))
a = render(only(pulse=1) + [JU("jwidth", 0.5)], note=57, hold=0.6, tail=0.1, tag="jusq")[:, 0]
h1, h2 = band(a[int(0.1 * RATE):int(0.5 * RATE)], 210, 230), band(a[int(0.1 * RATE):int(0.5 * RATE)], 430, 450)
check("A pulse of width 50 % has no even harmonics", h2 < 0.05 * h1, "%.1f / %.1f" % (h2, h1))
a = render(only(pulse=1) + [JU("jwidth", 0.2)], note=57, hold=0.6, tail=0.1, tag="jun")[:, 0]
h2n = band(a[int(0.1 * RATE):int(0.5 * RATE)], 430, 450)
check("A narrow pulse has even harmonics", h2n > 0.15 * band(a[int(0.1 * RATE):int(0.5 * RATE)], 210, 230))
a0 = render(only(pulse=1) + [JU("jwidth", 0.5), JU("jpwm", 0)], note=57, hold=0.8, tail=0.1, tag="jupw0")[:, 0]
a1 = render(only(pulse=1) + [JU("jwidth", 0.5), JU("jpwm", 1), JU("jpwmr", 4)], note=57, hold=0.8, tail=0.1, tag="jupw1")[:, 0]
e0 = [band(a0[int(t * RATE):int((t + 0.1) * RATE)], 430, 450) for t in (0.1, 0.2, 0.3, 0.4)]
e1 = [band(a1[int(t * RATE):int((t + 0.1) * RATE)], 430, 450) for t in (0.1, 0.2, 0.3, 0.4)]
check("PWM moves the pulse width over time", max(e1) > 5 * (max(e0) + 1e-6) and max(e1) > 1.5 * min(e1), "%.1f..%.1f vs %.2f" % (min(e1), max(e1), max(e0)))
for st in range(5):
    f, a = jpk(only(saw=1) + [JU("jstype", st)], tag="jusaw%d" % st)
    check("Alpha Juno Saw %d plays the keyboard pitch" % (st + 1), abs(f - 220) < 1.5 and rms(a[int(0.1 * RATE):int(0.6 * RATE)]) > 0.02 and np.isfinite(a).all(), "%.2f Hz" % f)
for pt in range(3):
    f, a = jpk(only(pulse=1) + [JU("jptype", pt)], tag="jupt%d" % pt)
    check("Alpha Juno Pulse %d plays the keyboard pitch" % (pt + 1), abs(f - 220) < 1.5, "%.2f Hz" % f)
for bt, want in ((0, 110), (1, 110), (2, 55), (3, 55), (4, 110), (5, 110)):
    f, a = jpk(only(sub=1) + [JU("jbtype", bt)], tag="jubt%d" % bt)
    check("Alpha Juno Sub %d sounds at %d Hz" % (bt + 1, want), abs(f - want) < 1.5 and rms(a[int(0.1 * RATE):int(0.6 * RATE)]) > 0.02, "%.2f Hz" % f)
a = render(only(saw=1) + [JU("jstype", 1), JU("jwidth", 0.5), JU("jpwm", 1), JU("jpwms", 1)], note=57, hold=0.8, tail=0.1, tag="jupwe")[:, 0]
check("PWM saw with the envelope as PWM source stays finite", np.isfinite(a).all() and rms(a[int(0.1 * RATE):int(0.6 * RATE)]) > 0.02)
a0 = render(only(saw=1), note=57, hold=0.8, tail=0.1, tag="juvib0")[:, 0]
a1 = render(only(saw=1) + [JU("jvib", 1), JU("jpwmr", 5)], note=57, hold=0.8, tail=0.1, tag="juvib1")[:, 0]
g0 = [peak_freq(a0[int(t * RATE):int((t + 0.08) * RATE)]) for t in np.arange(0.1, 0.6, 0.05)]
g1 = [peak_freq(a1[int(t * RATE):int((t + 0.08) * RATE)]) for t in np.arange(0.1, 0.6, 0.05)]
check("Vibrato moves the pitch with the LFO", (max(g1) - min(g1)) > 3 and (max(g0) - min(g0)) < 1.0, "%.1f vs %.1f Hz spread" % (max(g1) - min(g1), max(g0) - min(g0)))
ok = True
for t, nt in enumerate((24, 60, 96, 120)):
    a = render(JUNO + [JU("jsaw", 1), JU("jpulse", 1), JU("jsub", 1), JU("jnoise", 1), JU("jcurve", 1), JU("jdrift", 1), JU("jpwm", 1), JU("jvib", 1), JU("jstype", 1 + t), JU("jbtype", t + 2), JU("jptype", t % 3), P(0, "level", 1)], note=nt, hold=0.3, tail=0.05, tag="juext%d" % t)
    if not np.isfinite(a).all() or np.abs(a).max() > 4: ok = False
check("Juno DCO stays finite and bounded at extreme settings", ok)

# ---------------------------------------------------------------- mod matrix: Physical / Alpha Juno destinations and slots 21..256
CONST1 = [("shape", 0, "const", 1), (882, 1), (247, 6)]
def MM(slot, src, dst, amt):   # slot is 0-based
    b = L.mod_slot_base(slot)
    return [(b, src), (b + 1, dst), (b + 2, amt)]
# slot 1 (matrix slot 1, LFO 1 constant +1) -> Juno Saw Level of OSC 1 (j = 16): a silent saw becomes audible
a0 = render(only(saw=0.0), tag="mdj0")
a1 = render(only(saw=0.0) + MM(0, 1, L.phydst(0, 16), 1.0) + CONST1, tag="mdj1")
check("Mod destination 'Juno Saw Level' of OSC 1 opens a silent saw", rms(seg(a0)) < 0.002 and rms(seg(a1)) > 0.02, "%.4f -> %.4f" % (rms(seg(a0)), rms(seg(a1))))
def win(x, t0, t1): return x[int(t0 * RATE):int(t1 * RATE)]
# MOD-BIP: Bipolar switch of the envelopes (3100 + i) and Velocity (3110): value * 2 - 1
ENVH = [(267, 0.0), (269, 0.5)]    # Env 1: instant attack, sustain 0.5 (held for the whole test)
b_u = render(only(saw=0.0) + MM(0, 11, L.phydst(0, 16), 1.0) + ENVH, tag="bip_u")
b_b = render(only(saw=0.0) + MM(0, 11, L.phydst(0, 16), 1.0) + ENVH + [(3100, 1.0)], tag="bip_b")
check("Env Bipolar off: a sustain of 0.5 opens the saw (unipolar), on: it is mapped to 0 and the saw stays silent", rms(win(b_u, 0.3, 0.6)) > 0.01 and rms(win(b_b, 0.3, 0.6)) < 0.003, "%.4f / %.4f" % (rms(win(b_u, 0.3, 0.6)), rms(win(b_b, 0.3, 0.6))))
b_hi = render(only(saw=0.0) + MM(0, 11, L.phydst(0, 16), 1.0) + [(267, 0.0), (269, 1.0), (3100, 1.0)], tag="bip_hi")
check("Env Bipolar at sustain 1 gives +1 (full)", rms(win(b_hi, 0.3, 0.6)) > 0.01)
v_u = render(only(saw=0.0) + MM(0, 21, L.phydst(0, 16), 1.0), vel=64, tag="bip_vu")
v_b = render(only(saw=0.0) + MM(0, 21, L.phydst(0, 16), 1.0) + [(3110, 1.0)], vel=64, tag="bip_vb")
check("Velocity Bipolar: vel 64 is about 0 instead of 0.5", rms(win(v_u, 0.2, 0.6)) > 0.006 and rms(win(v_b, 0.2, 0.6)) < 0.004, "%.4f / %.4f" % (rms(win(v_u, 0.2, 0.6)), rms(win(v_b, 0.2, 0.6))))
v_h = render(only(saw=0.0) + MM(0, 21, L.phydst(0, 16), 1.0) + [(3110, 1.0)], vel=127, tag="bip_vh")
check("Velocity Bipolar: vel 127 is about +1", rms(win(v_h, 0.2, 0.6)) > 0.02)
# MOD-LFOBIP: polarity of the LFOs (3111 + i): Bipolar -1..1 (default) / Unipolar 0..1
LC0 = [("shape", 0, "const", 0), (882, 1), (247, 6)]
l_b = render(only(saw=0.0) + MM(0, 1, L.phydst(0, 16), 1.0) + LC0, tag="lfobip_b")
l_u = render(only(saw=0.0) + MM(0, 1, L.phydst(0, 16), 1.0) + LC0 + [(3111, 0.0)], tag="lfobip_u")
check("LFO Bipolar (default): a constant shape 0 gives 0 (silent), Unipolar maps it to 0.5 (opens)", rms(win(l_b, 0.3, 0.6)) < 0.003 and rms(win(l_u, 0.3, 0.6)) > 0.01, "%.4f / %.4f" % (rms(win(l_b, 0.3, 0.6)), rms(win(l_u, 0.3, 0.6))))
# the same destination of OSC 2 does not touch OSC 1
a2 = render(only(saw=0.0) + MM(0, 1, L.phydst(1, 16), 1.0) + CONST1, tag="mdj2")
check("Mod destination of OSC 2 leaves OSC 1 alone", rms(seg(a2)) < 0.002)
# Physical Material of OSC 1 (j = 5) changes the sound
pa = render(PHYS + [PH(0, "phbal", 0)], note=57, hold=0.6, tail=0.1, tag="mdp0")[:, 0]
pb = render(PHYS + [PH(0, "phbal", 0)] + MM(0, 1, L.phydst(0, 5), 1.0) + CONST1, note=57, hold=0.6, tail=0.1, tag="mdp1")[:, 0]
d = np.abs(pa[:int(0.5 * RATE)] - pb[:int(0.5 * RATE)]).max()
check("Mod destination 'Physical A Material' changes the sound", d > 0.01 and np.isfinite(pb).all(), "diff %.3f" % d)
# a slot far beyond the original 20 works: slot 21, 100 and 256
for sl in (20, 99, 255):
    a = render(only(saw=0.0) + MM(sl, 1, L.phydst(0, 16), 1.0) + CONST1, tag="mdslot%d" % sl)
    check("Mod matrix slot %d works" % (sl + 1), rms(seg(a)) > 0.02, "%.4f" % rms(seg(a)))
# 30 slots summing into one destination: 30 * 0.02 = 0.6, which moves a linear parameter by 0.6 * 50 % = 0.3
cmds = []
for sl in range(30): cmds += MM(sl, 1, L.phydst(0, 16), 0.02)
a = render(only(saw=0.0) + cmds + CONST1, tag="mdsum")
b = render(only(saw=0.3), tag="mdsum2")
check("30 mod slots add up on one destination", abs(rms(seg(a)) - rms(seg(b))) < 0.15 * rms(seg(b)) + 1e-4, "%.4f vs %.4f" % (rms(seg(a)), rms(seg(b))))
# clearing a high slot removes the modulation again
a = render(only(saw=0.0) + MM(99, 1, L.phydst(0, 16), 1.0) + MM(99, 0, 0, 0.0) + CONST1, tag="mdclr")
check("Clearing a high slot removes its modulation", rms(seg(a)) < 0.002)

# ---------------------------------------------------------------- per-slot Resonator stage and the pre-matrix order
RS = lambda key, v: P(0, key, v)
SAW = ["wt 0 saw", RS("level", 0.5), FOFF(0)]
base = SAW + [RS("rson", 0)]
a0 = render(base, note=45, hold=0.8, tail=0.1, tag="rs0")[:, 0]
a1 = render(SAW + [RS("rson", 1), RS("rsmod", 0), RS("rsdec", 3.0), RS("rsmix", 1.0), RS("rstune", 12)], note=45, hold=0.8, tail=0.1, tag="rs1")[:, 0]
w0, w1 = a0[int(0.2 * RATE):int(0.7 * RATE)], a1[int(0.2 * RATE):int(0.7 * RATE)]
r0 = band(w0, 210, 230) / (band(w0, 105, 115) + 1e-9); r1 = band(w1, 210, 230) / (band(w1, 105, 115) + 1e-9)
check("Resonator tuned an octave up (+12 st) emphasises 220 Hz over 110 Hz on a 110 Hz saw", r1 > 4 * r0 and np.isfinite(a1).all(), "%.2f -> %.2f" % (r0, r1))
a2 = render(SAW + [RS("rson", 1), RS("rsmix", 0.0)], note=45, hold=0.6, tail=0.1, tag="rs2")[:, 0]
check("Resonator mix 0 leaves the sound alone", np.abs(a2[:int(0.6 * RATE)] - a0[:int(0.6 * RATE)]).max() < 1e-4)
for m in range(9):
    a = render(SAW + [RS("rson", 1), RS("rsmod", m), RS("rsdec", 20), RS("rsmix", 1), RS("rsinh", 1)], note=45 + 3 * m, hold=0.4, tail=0.05, tag="rsm%d" % m)
    check("Resonator model %s stays finite and bounded" % L.PHY_MODELS[m], np.isfinite(a).all() and np.abs(a).max() < 4)
# order: distortion before / after the resonator differs
DST = [RS("dtype", 3), RS("ddrv", 1.0), RS("dmix", 1.0)]
RES = [RS("rson", 1), RS("rsdec", 1.0), RS("rsmix", 1.0)]
o1 = render(SAW + DST + RES + [RS("dpos", 2)], note=45, hold=0.6, tail=0.1, tag="ord2")[:, 0]   # Filter > Reso > Dist
o2 = render(SAW + DST + RES + [RS("dpos", 0)], note=45, hold=0.6, tail=0.1, tag="ord0")[:, 0]   # Filter > Dist > Reso
check("Pre-matrix order changes the result (Dist > Reso vs Reso > Dist)", np.abs(o1[:int(0.5 * RATE)] - o2[:int(0.5 * RATE)]).max() > 0.02 and np.isfinite(o1).all() and np.isfinite(o2).all())
ok = True
for t in range(6):
    a = render(SAW + DST + RES + [RS("fon", 1), RS("fcut", 800), RS("dpos", t), RS("rsdec", 20)], note=33 + 20 * (t % 3), hold=0.3, tail=0.05, tag="rsord%d" % t)
    if not np.isfinite(a).all() or np.abs(a).max() > 6: ok = False
check("All six pre-matrix orders stay finite and bounded", ok)

# ---------------------------------------------------------------- Alpha Juno unison and the Unison Drift / Phase parameters
JS = only(saw=1.0, pulse=0.0)
u1 = render(JS + [P(0, "uvox", 1)], hold=0.8, tail=0.05, tag="ju_u1")
check("Juno: one unison voice is centred", float(np.corrcoef(seg(u1)[:, 0], seg(u1)[:, 1])[0, 1]) > 0.999 and rms(seg(u1)) > 0.02)
u5 = render(JS + [P(0, "uvox", 5), P(0, "udet", 0.5), P(0, "uwid", 1)], hold=0.8, tail=0.05, tag="ju_u5")
check("Juno: unison widens the stereo image", float(np.corrcoef(seg(u5)[:, 0], seg(u5)[:, 1])[0, 1]) < 0.95)
check("Juno: unison keeps the level of a single voice (within 3 dB)", abs(20 * np.log10(rms(seg(u5)) / rms(seg(u1)))) < 3.0, "%.2f dB" % (20 * np.log10(rms(seg(u5)) / rms(seg(u1)))))
f1 = band(seg(u1)[:, 0], 100, 400); f5 = band(seg(u5)[:, 0], 100, 400)
sp1 = peak_freq(seg(u1)[:, 0]); sp5 = peak_freq(seg(u5)[:, 0])
check("Juno: unison voices are detuned around the pitch", abs(sp5 - sp1) < 8 and not np.allclose(u1[:, 0], u5[:, 0], atol=1e-3))
a_d0 = render(JS + [P(0, "uvox", 3), P(0, "udet", 0.2), P(0, "udrift", 0)], hold=0.8, tail=0.05, tag="ju_d0")
a_d1 = render(JS + [P(0, "uvox", 3), P(0, "udet", 0.2), P(0, "udrift", 1)], hold=0.8, tail=0.05, tag="ju_d1")
check("Juno: Unison Drift changes the sound and stays bounded", not np.allclose(a_d0, a_d1, atol=1e-3) and np.isfinite(a_d1).all() and np.abs(a_d1).max() < 4)
w_d0 = render(["wt 0 saw", FOFF(0), P(0, "uvox", 3), P(0, "udet", 0.2), P(0, "udrift", 0)], tag="wt_d0")
w_d1 = render(["wt 0 saw", FOFF(0), P(0, "uvox", 3), P(0, "udet", 0.2), P(0, "udrift", 1)], tag="wt_d1")
check("Wavetable: Unison Drift changes the sound and stays bounded", not np.allclose(w_d0, w_d1, atol=1e-3) and np.isfinite(w_d1).all() and np.abs(w_d1).max() < 4)
p0 = render(["wt 0 saw", FOFF(0), P(0, "uvox", 4), P(0, "udet", 0.0), P(0, "uphase", 0)], tag="wt_p0")
p1 = render(["wt 0 saw", FOFF(0), P(0, "uvox", 4), P(0, "udet", 0.0), P(0, "uphase", 1)], tag="wt_p1")
check("Unison Phase: voices at the same pitch add up fully without it, partly cancel with it", rms(seg(p0)) > 1.15 * rms(seg(p1)), "%.4f vs %.4f" % (rms(seg(p0)), rms(seg(p1))))
ok = True
for t in range(4):
    a = render(JUNO + [JU("jsaw", 1), JU("jpulse", 1), JU("jsub", 1), JU("jnoise", 1), JU("jdrift", 1), JU("jstype", t), JU("jbtype", t + 1), P(0, "uvox", 7), P(0, "udet", 1.0), P(0, "udrift", 1), P(0, "uphase", 1), P(0, "ustyle", t), P(0, "level", 1)],
               note=(24, 60, 96, 120)[t], hold=0.3, tail=0.05, tag="juuni%d" % t)
    if not np.isfinite(a).all() or np.abs(a).max() > 6: ok = False
check("Juno unison stays finite and bounded at extreme settings", ok)

# ---------------------------------------------------------------- resonator mode edits (modLoad)
def ME(bank, i, f=1.0, g=1.0, d=1.0): return "moded %d %d %s %s %s" % (bank, i, f, g, d)
base = render(PHYS + [PH(0, "phmodA", 0), PH(0, "phdecA", 1.0), PH(0, "phhitA", 0.5), PH(0, "phmix", 1.0), PH(0, "phbal", 0.0)], note=57, hold=0.6, tail=0.1, tag="me0")
e_f = render(["moded 0 2 1.5 1 1"] + PHYS + [PH(0, "phmodA", 0), PH(0, "phdecA", 1.0), PH(0, "phhitA", 0.5), PH(0, "phmix", 1.0), PH(0, "phbal", 0.0)], note=57, hold=0.6, tail=0.1, tag="me1")
check("mode edit: moving a mode changes the Physical sound", not np.allclose(base, e_f, atol=1e-3) and np.isfinite(e_f).all())
mute = ["moded 0 %d 1 0 1" % i for i in range(1, 16)]
e_m = render(mute + PHYS + [PH(0, "phmodA", 0), PH(0, "phdecA", 1.0), PH(0, "phhitA", 0.5), PH(0, "phmix", 1.0), PH(0, "phbal", 0.0)], note=57, hold=0.6, tail=0.1, tag="me2")
ff, XX = spec(seg(e_m)[:, 0])
check("mode edit: muting modes 2..16 leaves the fundamental", rms(seg(e_m)) > 1e-3 and abs(peak_freq(seg(e_m)[:, 0]) - 220.0) < 8.0, "%.1f Hz" % peak_freq(seg(e_m)[:, 0]))
e_r = render(["moded 0 reset"] + mute[:0] + ["moded 0 3 2 2 2", "moded 0 reset"] + PHYS + [PH(0, "phmodA", 0), PH(0, "phdecA", 1.0), PH(0, "phhitA", 0.5), PH(0, "phmix", 1.0), PH(0, "phbal", 0.0)], note=57, hold=0.6, tail=0.1, tag="me3")
check("mode edit: reset restores the original sound", np.allclose(base, e_r, atol=1e-4))
e_d = render(["moded 0 0 1 1 0.1"] + PHYS + [PH(0, "phmodA", 0), PH(0, "phdecA", 1.0), PH(0, "phhitA", 0.5), PH(0, "phmix", 1.0), PH(0, "phbal", 0.0)], note=57, hold=0.6, tail=0.1, tag="me4")
check("mode edit: decay multiplier shortens the ring", rms(e_d[int(0.5 * RATE):int(0.7 * RATE)]) < 0.6 * rms(base[int(0.5 * RATE):int(0.7 * RATE)]), "%.4f vs %.4f" % (rms(e_d[int(0.5 * RATE):int(0.7 * RATE)]), rms(base[int(0.5 * RATE):int(0.7 * RATE)])))
SAWR = [P(0, "type", 0), FOFF(0), P(0, "level", 0.8)]
r0 = render(["wt 0 saw"] + SAWR + [RS("rson", 1), RS("rsdec", 1.0), RS("rsmix", 1.0)], note=57, hold=0.5, tail=0.1, tag="mr0")
r1 = render(["wt 0 saw", "moded 2 4 2 3 1"] + SAWR + [RS("rson", 1), RS("rsdec", 1.0), RS("rsmix", 1.0)], note=57, hold=0.5, tail=0.1, tag="mr1")
check("mode edit: the Resonator stage (set 2) follows the edit, set 0 does not touch it", not np.allclose(r0, r1, atol=1e-3))
r2 = render(["wt 0 saw", "moded 0 4 2 3 1"] + SAWR + [RS("rson", 1), RS("rsdec", 1.0), RS("rsmix", 1.0)], note=57, hold=0.5, tail=0.1, tag="mr2")
check("mode edit: edits of Physical A leave the Resonator stage alone", np.allclose(r0, r2, atol=1e-5))

# ---------------------------------------------------------------- Kick source (tools/kick/build_kick.py)
def KP(o, key, v): return (L.kick_id(o, [q[0] for q in L.KICK if q[1] == key][0]), v)
KBASE = [P(0, "type", 5), P(0, "level", 1.0), FOFF(0)]
def kick(o_kw=None, note=36, tag="k", hold=1.0, tail=0.4, **kw):
    return render(KBASE + [KP(0, k, v) for k, v in kw.items()], note=note, hold=hold, tail=tail, tag=tag)[:, 0]
kd = [kick(kmode=m, tag="km%d" % m) for m in range(4)]
for m, nm in enumerate(L.KICK_MODES):
    check("kick %s finite, audible and bounded" % nm, np.isfinite(kd[m]).all() and 0.05 < np.abs(kd[m]).max() < 2.0, "peak %.3f" % np.abs(kd[m]).max())
    f_early = peak_freq(kd[m][int(0.06 * RATE):int(0.11 * RATE)]); f_late = peak_freq(kd[m][int(0.3 * RATE):int(0.55 * RATE)])
    check("kick %s: the pitch falls to the played note (65.4 Hz)" % nm, f_early > f_late * 1.2 and abs(f_late - 65.4) < 6.0, "%.1f -> %.1f Hz" % (f_early, f_late))
check("kick modes differ", all(not np.allclose(kd[0], kd[m], atol=1e-3) for m in (1, 2, 3)))
f0 = peak_freq(kick(ksweep=0.0, tag="ks0")[int(0.06 * RATE):int(0.4 * RATE)])
check("kick Sweep 0: no pitch fall", abs(f0 - 65.4) < 4.0, "%.1f Hz" % f0)
ld = kick(kdec=2000, tag="kdl"); sd = kick(kdec=80, tag="kds")
check("kick Decay shortens / lengthens the body", rms(ld[int(0.4 * RATE):int(0.5 * RATE)]) > 10 * rms(sd[int(0.4 * RATE):int(0.5 * RATE)]) + 1e-5, "%.4f vs %.4f" % (rms(ld[int(0.4 * RATE):int(0.5 * RATE)]), rms(sd[int(0.4 * RATE):int(0.5 * RATE)])))
c0 = kick(kclick=0.0, kdec=20, tag="kc0"); c1 = kick(kclick=1.0, kcltone=1.0, kdec=20, tag="kc1")
check("kick Click adds high frequencies at the start", band(c1[int(0.05 * RATE):int(0.07 * RATE)], 3000, 12000) > 3 * band(c0[int(0.05 * RATE):int(0.07 * RATE)], 3000, 12000) + 1e-6)
d0 = kick(kdrive=0.0, tag="kd0"); d1 = kick(kdrive=1.0, kdtype=0, tag="kd1")
check("kick Drive adds harmonics", band(d1[int(0.1 * RATE):int(0.5 * RATE)], 150, 1500) > 1.5 * band(d0[int(0.1 * RATE):int(0.5 * RATE)], 150, 1500))
check("kick Drive curves differ", all(not np.allclose(d1, kick(kdrive=1.0, kdtype=c, tag="kdc%d" % c), atol=1e-3) for c in range(1, 6)))
sb0 = kick(ksub=0.0, kdec=600, tag="kb0"); sb1 = kick(ksub=1.0, kdec=600, tag="kb1")
check("kick Sub adds energy an octave below the note", band(sb1[int(0.3 * RATE):int(0.8 * RATE)], 25, 40) > 2 * band(sb0[int(0.3 * RATE):int(0.8 * RATE)], 25, 40))
nz0 = kick(knoise=0.0, tag="kn0"); nz1 = kick(knoise=1.0, tag="kn1")
check("kick Noise adds high-frequency tail", band(nz1[int(0.1 * RATE):int(0.4 * RATE)], 4000, 16000) > 3 * band(nz0[int(0.1 * RATE):int(0.4 * RATE)], 4000, 16000))
t0 = kick(ktune=0, tag="kt0"); t1 = kick(ktune=12, ksweep=0.0, tag="kt1")
check("kick Tune +12 st raises the body an octave", abs(peak_freq(t1[int(0.1 * RATE):int(0.4 * RATE)]) - 130.8) < 8.0)
# retrigger: every note restarts the envelope
rt = render(KBASE + ["wt 0 sine"], note=36, hold=0.3, tail=0.1, tag="krt")
# mod destination: Kick Decay (j = 4, logarithmic) of OSC 1 from a constant LFO
k0 = kick(kdec=100, tag="kmd0"); k1 = render(KBASE + [KP(0, "kdec", 100)] + MM(0, 1, L.kickdst(0, 4), 0.5) + CONST1, note=36, hold=1.0, tail=0.4, tag="kmd1")[:, 0]
check("Mod destination 'Kick Decay' of OSC 1 lengthens the kick", rms(k1[int(0.15 * RATE):int(0.3 * RATE)]) > 3 * rms(k0[int(0.15 * RATE):int(0.3 * RATE)]) + 1e-5, "%.4f vs %.4f" % (rms(k1[int(0.15 * RATE):int(0.3 * RATE)]), rms(k0[int(0.15 * RATE):int(0.3 * RATE)])))
k2 = render(KBASE + [KP(0, "kdec", 100)] + MM(0, 1, L.kickdst(1, 4), 0.5) + CONST1, note=36, hold=1.0, tail=0.4, tag="kmd2")[:, 0]
check("Mod destination of OSC 2 leaves the OSC 1 kick alone", np.allclose(k0, k2, atol=1e-4))
# two kicks at once (different slots) and polyphony stay finite
two = render(KBASE + [P(1, "type", 5), P(1, "level", 1.0), FOFF(1), KP(1, "kmode", 3)], note=36, hold=0.5, tail=0.3, tag="k2")
check("two kick slots together stay finite", np.isfinite(two).all() and np.abs(two).max() < 4.0)

def win(x, t0, t1): return x[int(t0 * RATE):int(t1 * RATE)]
# ---------------------------------------------------------------- Wave Terrain parameters (ids TER_BASE + 16 * slot + j, mod destinations 540 + ...)
def ter(extra=(), note=57, tag="tx", hold=0.8, tail=0.2):
    return render(TBASE + list(extra), note=note, hold=hold, tail=tail, tag=tag)[:, 0]
def tw(x): return win(x, 0.3, 0.7)
tb = ter([P(0, "tterr", 7)], tag="tx0")
check("Terrain: radius 0 gives silence (the orbit is a point, DC is blocked)", rms(tw(ter([P(0, "tterr", 7), TP(0, "trx", 0), TP(0, "try", 0)], tag="txr"))) < 0.02 * rms(tw(tb)))
check("Terrain: the center moves the orbit over the terrain", rms(tw(ter([P(0, "tterr", 7), TP(0, "tcx", 0.8), TP(0, "tcy", -0.6)], tag="txc")) - tw(tb)) > 0.1 * rms(tw(tb)))
check("Terrain: scale changes the sound", rms(tw(ter([P(0, "tterr", 7), P(0, "tscale", 1.0)], tag="txs")) - tw(tb)) > 0.1 * rms(tw(tb)))
check("Terrain: warp and fold change the sound", rms(tw(ter([P(0, "tterr", 7), P(0, "twarp", 1.0)], tag="txw")) - tw(tb)) > 0.1 * rms(tw(tb)) and rms(tw(ter([P(0, "tterr", 7), P(0, "tfold", 1.0)], tag="txf")) - tw(tb)) > 0.1 * rms(tw(tb)))
check("Terrain: morph 0 is terrain A, morph 1 is terrain B", np.allclose(tw(ter([P(0, "tterr", 7), TP(0, "tterr2", 3), TP(0, "tmorph", 0)], tag="txm0")), tw(tb), atol=1e-5)
      and np.allclose(tw(ter([P(0, "tterr", 7), TP(0, "tterr2", 3), TP(0, "tmorph", 1)], tag="txm1")), tw(ter([P(0, "tterr", 3)], tag="txb")), atol=1e-5))
check("Terrain: orbit ratio 2 changes the waveform", rms(tw(ter([P(0, "tterr", 7), TP(0, "tratio", 2.0)], tag="txra")) - tw(tb)) > 0.1 * rms(tw(tb)))
sm = ter([P(0, "tterr", 10), TP(0, "tsmooth", 1.0)], note=60, tag="txsm1"); sn = ter([P(0, "tterr", 10), TP(0, "tsmooth", 0.0)], note=60, tag="txsm0")
check("Terrain: Smooth removes high frequencies", band(tw(sm), 4000, 20000) < 0.5 * band(tw(sn), 4000, 20000), "%.3f %.3f" % (band(tw(sm), 4000, 20000), band(tw(sn), 4000, 20000)))
check("Terrain: drive and bits change the waveform and stay bounded", rms(tw(ter([P(0, "tterr", 7), TP(0, "tdrive", 1.0)], tag="txd")) - tw(tb)) > 0.05 * rms(tw(tb)) and rms(tw(ter([P(0, "tterr", 7), TP(0, "tbits", 3)], tag="txbt")) - tw(tb)) > 0.05 * rms(tw(tb)) and np.abs(ter([P(0, "tterr", 7), TP(0, "tdrive", 1.0)], tag="txd")).max() < 2)
mv = ter([P(0, "tterr", 1), TP(0, "tmdep", 1.0), TP(0, "tmrate", 3.0)], tag="txmv")
check("Terrain: a moving center modulates the sound over time", abs(rms(win(mv, 0.3, 0.45)) / max(rms(win(mv, 0.45, 0.6)), 1e-9) - 1) > 0.02 or abs(band(win(mv, 0.3, 0.5), 100, 1000) / max(band(win(mv, 0.5, 0.7), 100, 1000), 1e-9) - 1) > 0.02)
# velocity > radius
v0 = render(TBASE + [P(0, "tterr", 7), TP(0, "tvel", 1.0)], note=57, hold=0.8, tail=0.2, tag="txv0", vel=20)[:, 0]; v1 = render(TBASE + [P(0, "tterr", 7), TP(0, "tvel", 1.0)], note=57, hold=0.8, tail=0.2, tag="txv1", vel=127)[:, 0]
check("Terrain: velocity widens the orbit", rms(tw(v1)) > 1.2 * rms(tw(v0)), "%.3f %.3f" % (rms(tw(v1)), rms(tw(v0))))
# mod destination: Orbit Radius X (j = 2) of OSC 1 from a constant LFO; OSC 2's destination leaves OSC 1 alone
m1 = render(TBASE + [P(0, "tterr", 7), TP(0, "trx", 0.0), TP(0, "try", 0.0)] + MM(0, 1, L.terdst(0, 2), 1.0) + MM(1, 1, L.terdst(0, 3), 1.0) + CONST1, note=57, hold=0.8, tail=0.2, tag="txm1x")[:, 0]
check("Mod destination 'Terrain Orbit Radius X / Y' of OSC 1 opens the orbit", rms(tw(m1)) > 0.2 * rms(tw(tb)), "%.4f %.4f" % (rms(tw(m1)), rms(tw(tb))))
m2 = render(TBASE + [P(0, "tterr", 7)] + MM(0, 1, L.terdst(1, 2), 1.0) + CONST1, note=57, hold=0.8, tail=0.2, tag="txm2x")[:, 0]
check("Mod destination of OSC 2 leaves the OSC 1 terrain alone", np.allclose(tw(m2), tw(tb), atol=1e-4))

# ---------------------------------------------------------------- Waveguide source (type 6): ids WG_BASE + 16 * slot + j, mod destinations 636 + ...
def WP(o, key, v):
    for q in L.WG:
        if q[1] == key: return (L.wg_id(o, q[0]), v)
    return P(o, key, v)
WBASE = [P(0, "type", 6), P(0, "level", 0.8), FOFF(0)]
def wg(model, extra=(), note=57, tag="wgx", hold=0.8, tail=0.2, vel=100):
    return render(WBASE + [WP(0, "wmodel", model)] + [WP(0, k, v) for k, v in extra], note=note, hold=hold, tail=tail, tag=tag, vel=vel)[:, 0]
def peak_near(x, f0, tol=0.06):
    f, X = spec(x); m = (f > f0 * (1 - tol)) & (f < f0 * (1 + tol)); X = np.where(m, X, 0); i = int(np.argmax(X))
    a, b, c = np.log(X[i - 1] + 1e-12), np.log(X[i] + 1e-12), np.log(X[i + 1] + 1e-12); return f[i] + 0.5 * (a - c) / (a - 2 * b + c) * (f[1] - f[0])
def hfrac(x, f0=3000):
    f, X = spec(x); return float(np.sqrt(np.sum(X[f > f0] ** 2)) / (np.sqrt(np.sum(X ** 2)) + 1e-12))
for m, name in enumerate(L.WG_MODELS):
    a = wg(m, tag="wg%d" % m)
    check("Waveguide %s sounds and stays finite" % name, np.isfinite(a).all() and rms(win(a, 0.1, 0.4)) > 5e-3 and np.abs(a).max() < 1.0, "rms %.3f peak %.2f" % (rms(win(a, 0.1, 0.4)), np.abs(a).max()))
    errs = []
    for note in (45, 57, 69):
        f0 = 440 * 2 ** ((note - 69) / 12); x = wg(m, note=note, tag="wgp%d" % m)
        errs.append(1200 * math.log2(peak_near(win(x, 0.3, 0.7) if m < 3 or 8 <= m <= 13 else win(x, 0.03, 0.3), f0) / f0))
    check("Waveguide %s follows the keyboard (A2, A3, A4 within 12 cents)" % name, max(abs(e) for e in errs) < 12, "%s cents" % ["%.1f" % e for e in errs])
# medieval instruments (WG-MEDIEVAL)
def partial(x, hz, tol=0.03):
    f, X = spec(x); k = (f > hz * (1 - tol)) & (f < hz * (1 + tol)); return float(X[k].max())
bp = wg(12, note=57, tag="wmb"); sh = wg(10, note=57, tag="wms")
check("Bagpipe: the drone sounds an octave below the note", partial(win(bp, 0.3, 0.7), 110.0) > 4 * partial(win(sh, 0.3, 0.7), 110.0), "%.1f vs %.1f" % (partial(win(bp, 0.3, 0.7), 110.0), partial(win(sh, 0.3, 0.7), 110.0)))
lu = wg(5, note=57, tag="wml"); ks = wg(0, note=57, tag="wmk")
check("Lute: the second string of the course adds a detuned partial", rms(win(lu, 0.1, 0.5) - win(ks, 0.1, 0.5)) > 0.2 * rms(win(ks, 0.1, 0.5)))
check("Recorder: blown pipe is audible and rings at the note", rms(win(wg(13, note=69, tag="wmr"), 0.2, 0.6)) > 0.01)
check("Crumhorn: the buzzing reed adds high frequencies against the clarinet", hfrac(win(wg(11, tag="wmh"), 0.3, 0.7), 1500) > hfrac(win(wg(2, tag="wmb1"), 0.3, 0.7), 1500))
bad = 0
for m in range(5):
    for note, vel, ex in ((24, 1, [("wexc", 1.0), ("wnoise", 1.0), ("wnl", 1.0), ("wstretch", 1.0), ("wsnare", 1.0), ("wdrive", 1.0), ("wglide", 1.0)]), (108, 127, [("wexc", 0.0), ("wtone", 0.0), ("wdecay", 1.0)]), (60, 127, [("wbody", 1.0), ("wexc", 1.0), ("wdecay", 1.0)])):
        x = wg(m, ex, note=note, vel=vel, tag="wgs", hold=0.5, tail=0.3)
        if not (np.isfinite(x).all() and np.abs(x).max() < 1.0): bad += 1
check("Waveguide: extreme notes, velocities and settings stay finite and bounded", bad == 0, "%d bad" % bad)
k0 = wg(0, tag="wk0")
check("Karplus-Strong: Tone changes the brightness", hfrac(win(wg(0, [("wtone", 0.0)], tag="wk1"), 0.05, 0.3)) < 0.5 * hfrac(win(wg(0, [("wtone", 1.0)], tag="wk2"), 0.05, 0.3)))
check("Karplus-Strong: Noise adds high frequencies", hfrac(win(wg(0, [("wnoise", 1.0)], tag="wk3"), 0.05, 0.3)) > 2 * hfrac(win(k0, 0.05, 0.3)))
check("Karplus-Strong: Decay lengthens the note", rms(win(wg(0, [("wdecay", 0.9)], tag="wk4"), 0.5, 0.8)) > 5 * rms(win(k0, 0.5, 0.8)))
st = wg(0, [("wstretch", 1.0)], tag="wk5")
check("Karplus-Strong: Stretch sharpens the partials but keeps the pitch", abs(1200 * math.log2(peak_near(win(st, 0.05, 0.4), 220) / 220)) < 8 and 1200 * math.log2(peak_near(win(st, 0.05, 0.4), 442, 0.05) / 440) > 5)
gl = wg(0, [("wglide", 1.0)], tag="wk6")
check("Karplus-Strong: Tension raises the pitch at the start", peak_near(win(gl, 0.03, 0.12), 220, 0.12) > 1.04 * peak_near(win(gl, 0.5, 0.8), 220, 0.12))
check("Karplus-Strong: velocity scales the loudness", rms(win(wg(0, vel=127, tag="wk7"), 0.05, 0.3)) > 1.8 * rms(win(wg(0, vel=20, tag="wk8"), 0.05, 0.3)))
check("Karplus-Strong: Saturation, Body and Drive change the sound", all(rms(win(wg(0, [(k, 1.0)], tag="wk9"), 0.05, 0.3) - win(k0, 0.05, 0.3)) > 0.05 * rms(win(k0, 0.05, 0.3)) for k in ("wnl", "wbody", "wdrive")))
b0 = wg(1, tag="wb0")
check("Bowed String: bow pressure and position change the sound", rms(win(wg(1, [("wexc", 1.0)], tag="wb1") - b0, 0.3, 0.7)) > 0.1 * rms(win(b0, 0.3, 0.7)) and rms(win(wg(1, [("wpos", 1.0)], tag="wb2") - b0, 0.3, 0.7)) > 0.1 * rms(win(b0, 0.3, 0.7)))
check("Bowed String: a slow Attack delays the start", rms(win(wg(1, [("watk", 1.0)], tag="wb3"), 0.05, 0.15)) < 0.2 * rms(win(wg(1, [("watk", 0.0)], tag="wb4"), 0.05, 0.15)))
c_ok = [rms(win(wg(2, [("wexc", v)], tag="wc%d" % int(v * 10)), 0.3, 0.7)) > 0.02 for v in (0.0, 0.5, 1.0)] + [rms(win(wg(2, [("wpos", v)], tag="wd%d" % int(v * 10)), 0.3, 0.7)) > 0.02 for v in (0.0, 1.0)]
check("Clarinet: sounds over the whole Breath and Reed Stiffness range", all(c_ok), str(c_ok))
bd = wg(3, tag="wn0"); pk0 = peak_near(win(bd, 0.02, 0.3), 2.756 * 220, 0.1); pk1 = peak_near(win(wg(3, [("wstretch", 1.0)], tag="wn1"), 0.02, 0.3), 2.0 * 220, 0.1)
check("Banded Waveguide: Mode Ratios move the bands (bar 2.756, harmonic 2.0)", abs(pk0 / 220 - 2.756) < 0.05 and abs(pk1 / 220 - 2.0) < 0.05, "%.3f %.3f" % (pk0 / 220, pk1 / 220))
check("Banded Waveguide: hardness, position and decay change the sound", all(rms(win(wg(3, [(k, v)], tag="wn2") - bd, 0.02, 0.4)) > 0.1 * rms(win(bd, 0.02, 0.4)) for k, v in (("wexc", 1.0), ("wpos", 1.0), ("wdecay", 0.2))))
d0 = wg(4, tag="wr0")
check("Drum: Snare adds a noise layer", hfrac(win(wg(4, [("wsnare", 1.0)], tag="wr1"), 0.02, 0.3)) > 100 * hfrac(win(d0, 0.02, 0.3)) + 0.3)
check("Drum: strike position and hardness change the sound", rms(win(wg(4, [("wpos", 1.0)], tag="wr2") - d0, 0.02, 0.3)) > 0.2 * rms(win(d0, 0.02, 0.3)) and rms(win(wg(4, [("wexc", 1.0)], tag="wr3") - d0, 0.02, 0.3)) > 0.1 * rms(win(d0, 0.02, 0.3)))
dt = wg(4, [("wglide", 1.0)], tag="wr4", hold=1.0)
check("Drum: Tension raises the pitch after the strike and lets it fall back", peak_near(win(dt, 0.08, 0.16), 220, 0.6) > 1.25 * 220 and peak_near(win(dt, 0.55, 0.8), 220, 0.6) < 1.1 * peak_near(win(dt, 0.08, 0.16), 220, 0.6) and peak_near(win(dt, 0.55, 0.8), 220, 0.6) < 240)
# mod destination 'OSC 1 Waveguide Decay' (j = 1): a constant LFO opens the decay of OSC 1; OSC 2's destination leaves OSC 1 alone
mm = render(WBASE + [WP(0, "wmodel", 0), WP(0, "wdecay", 0.2)] + MM(0, 1, L.wgdst(0, 1), 1.0) + CONST1, note=57, hold=0.8, tail=0.2, tag="wgm1")[:, 0]
ref = wg(0, [("wdecay", 0.2)], tag="wgm0")
check("Mod destination 'Waveguide Decay' of OSC 1 lengthens the note", rms(win(mm, 0.5, 0.8)) > 5 * max(rms(win(ref, 0.5, 0.8)), 1e-6), "%.4f %.4f" % (rms(win(mm, 0.5, 0.8)), rms(win(ref, 0.5, 0.8))))
mo = render(WBASE + [WP(0, "wmodel", 0), WP(0, "wdecay", 0.2)] + MM(0, 1, L.wgdst(1, 1), 1.0) + CONST1, note=57, hold=0.8, tail=0.2, tag="wgm2")[:, 0]
check("Mod destination of OSC 2 leaves the OSC 1 waveguide alone", np.allclose(win(mo, 0.1, 0.8), win(ref, 0.1, 0.8), atol=1e-4))
two = render(WBASE + [WP(0, "wmodel", 3), P(1, "type", 6), P(1, "level", 0.8), FOFF(1), WP(1, "wmodel", 4)], note=57, hold=0.5, tail=0.3, tag="wg2")
check("two Waveguide slots together stay finite", np.isfinite(two).all() and np.abs(two).max() < 1.0)


# ---------------------------------------------------------------- JP-8080 source (type 7): ids JP_BASE + 16 * slot + j, mod destinations 732 + ...
def JPP(o, key, v):
    for q in L.JP:
        if q[1] == key: return (L.jp_id(o, q[0]), v)
    return P(o, key, v)
JBASE = [P(0, "type", 7), P(0, "level", 0.8), FOFF(0)]
def jpr(wave, extra=(), note=57, tag="jpx", hold=0.6, tail=0.2, vel=100, ch=0):
    r = render(JBASE + [JPP(0, "jpwave", wave)] + [JPP(0, k, v) for k, v in extra], note=note, hold=hold, tail=tail, tag=tag, vel=vel)
    return r[:, ch]
for w, name in enumerate(L.JP_WAVES):
    a = jpr(w, tag="jp%d" % w)
    check("JP-8080 %s sounds and stays finite" % name, np.isfinite(a).all() and rms(win(a, 0.1, 0.5)) > 5e-3 and np.abs(a).max() < 1.0, "rms %.3f peak %.2f" % (rms(win(a, 0.1, 0.5)), np.abs(a).max()))
    if w in (0, 1, 2, 3, 5, 7, 8):
        errs = []
        for note in (45, 57, 69):
            f0 = 440 * 2 ** ((note - 69) / 12); x = jpr(w, note=note, tag="jpp%d" % w, extra=[("jpfb", 0.0), ("jpfbc", 0.0), ("jptmd", 0.0)] if w in (7, 8) else [])
            errs.append(1200 * math.log2(peak_near(win(x, 0.1, 0.5), f0) / f0))
        check("JP-8080 %s follows the keyboard (A2, A3, A4 within 12 cents)" % name, max(abs(e) for e in errs) < 12, "%s cents" % ["%.1f" % e for e in errs])
bad = 0
for w in range(9):
    for note, vel, ex in ((24, 1, [("jpfb", 1.0), ("jpdrv", 1.0), ("jpnz", 1.0), ("jpsub", 1.0), ("jpdet", 1.0)]), (120, 127, [("jpfb", 1.0), ("jpfbc", 1.0), ("jptmd", 1.0), ("jptmr", 1.0), ("jpstilt", 0.0)]), (60, 127, [("jpmix", 1.0), ("jpwid", 1.0), ("jpspk", 1.0), ("jppwm", 1.0)])):
        x = jpr(w, ex, note=note, vel=vel, tag="jps", hold=0.4, tail=0.2)
        if not (np.isfinite(x).all() and np.abs(x).max() < 1.0): bad += 1
check("JP-8080: extreme notes, velocities and settings stay finite and bounded", bad == 0, "%d bad" % bad)
ss = jpr(6, tag="jps0")
check("Super Saw: Detune spreads the spectrum around the note", abs(rms(win(jpr(6, [("jpdet", 1.0)], tag="jps1") - ss, 0.1, 0.5))) > 0.3 * rms(win(ss, 0.1, 0.5)))
l, r_ = jpr(6, [("jpwid", 1.0)], tag="jps2", ch=0), jpr(6, [("jpwid", 1.0)], tag="jps2", ch=1)
m0, m1 = jpr(6, [("jpwid", 0.0)], tag="jps3", ch=0), jpr(6, [("jpwid", 0.0)], tag="jps3", ch=1)
check("Super Saw: Width makes it stereo, 0 makes it mono", rms(win(l - r_, 0.1, 0.5)) > 0.2 * rms(win(l, 0.1, 0.5)) and rms(win(m0 - m1, 0.1, 0.5)) < 1e-4, "%.4f %.6f" % (rms(win(l - r_, 0.1, 0.5)), rms(win(m0 - m1, 0.1, 0.5))))
sq = jpr(1, tag="jq0")
check("Square: Pulse Width changes the sound", rms(win(jpr(1, [("jppw", 0.15)], tag="jq1") - sq, 0.1, 0.5)) > 0.3 * rms(win(sq, 0.1, 0.5)))
check("Feedback Osc: Feedback adds harmonics to the sine", hfrac(win(jpr(7, [("jpfb", 1.0)], tag="jf1"), 0.1, 0.5), 1000) > 20 * hfrac(win(jpr(7, [("jpfb", 0.0), ("jpfbc", 0.0)], tag="jf0"), 0.1, 0.5), 1000) + 0.02)
check("Tri Mod: Mod Depth adds harmonics to the triangle", hfrac(win(jpr(8, [("jptmd", 1.0), ("jptmr", 0.7)], tag="jt1"), 0.1, 0.5), 1000) > 3 * hfrac(win(jpr(8, [("jptmd", 0.0)], tag="jt0"), 0.1, 0.5), 1000))
check("Spectrum: Tilt darkens the wave", hfrac(win(jpr(5, [("jpstilt", 1.0)], tag="jx1"), 0.1, 0.5), 1000) < 0.5 * hfrac(win(jpr(5, [("jpstilt", 0.0)], tag="jx0"), 0.1, 0.5), 1000))
mm = render(JBASE + [JPP(0, "jpwave", 7), JPP(0, "jpfb", 0.0), JPP(0, "jpfbc", 0.0)] + MM(0, 1, L.jpdst(0, 7), 1.0) + CONST1, note=57, hold=0.6, tail=0.2, tag="jm1")[:, 0]
check("Mod destination 'JP Feedback' of OSC 1 adds harmonics", hfrac(win(mm, 0.1, 0.5), 1000) > 20 * hfrac(win(jpr(7, [("jpfb", 0.0), ("jpfbc", 0.0)], tag="jf0"), 0.1, 0.5), 1000) + 0.02)
mo = render(JBASE + [JPP(0, "jpwave", 7), JPP(0, "jpfb", 0.0), JPP(0, "jpfbc", 0.0)] + MM(0, 1, L.jpdst(1, 7), 1.0) + CONST1, note=57, hold=0.6, tail=0.2, tag="jm2")[:, 0]
check("Mod destination of OSC 2 leaves the OSC 1 JP-8080 alone", np.allclose(win(mo, 0.1, 0.5), win(jpr(7, [("jpfb", 0.0), ("jpfbc", 0.0)], tag="jf0"), 0.1, 0.5), atol=1e-4))
two = render(JBASE + [JPP(0, "jpwave", 6), P(1, "type", 7), P(1, "level", 0.8), FOFF(1), JPP(1, "jpwave", 5)], note=57, hold=0.5, tail=0.3, tag="jp2")
check("two JP-8080 slots together stay finite", np.isfinite(two).all() and np.abs(two).max() < 1.0)


# ---------------------------------------------------------------- Granular source (type 8): ids GR_BASE + 16 * slot + j, mod destinations 828 + ...
def GP(o, key, v):
    for q in L.GR:
        if q[1] == key: return (L.gr_id(o, q[0]), v)
    return P(o, key, v)
GSMP = ["smp 0 sine 261.6256"]
GBASE = GSMP + [P(0, "type", 8), P(0, "level", 0.8), FOFF(0)]
def gr(extra=(), note=60, tag="grx", hold=0.8, tail=0.2, vel=100, ch=0):
    return render(GBASE + [GP(0, k, v) for k, v in extra], note=note, hold=hold, tail=tail, tag=tag, vel=vel)[:int((0.05 + hold + tail) * RATE) - 64, ch]
g0 = gr(tag="gr0")
check("Granular sounds and stays finite", np.isfinite(g0).all() and rms(win(g0, 0.2, 0.7)) > 5e-3 and np.abs(g0).max() < 1.0, "rms %.3f peak %.2f" % (rms(win(g0, 0.2, 0.7)), np.abs(g0).max()))
errs = []
for note in (48, 60, 72):
    f0 = 261.6256 * 2 ** ((note - 60) / 12); x = gr(note=note, tag="grp", extra=[("gspray", 0.0), ("gpitch", 0.0), ("gsize", 0.9), ("gdens", 0.4), ("gjit", 0.0)])
    errs.append(1200 * math.log2(peak_near(win(x, 0.2, 0.7), f0, 0.1) / f0))
check("Granular follows the keyboard relative to the root note (C2, C3, C4 within 40 cents with long grains: the grain phases are random)", max(abs(e) for e in errs) < 40, "%s cents" % ["%.1f" % e for e in errs])
check("Granular without a sample is silent", rms(render(["p %d 8" % L.pid(0, K["type"]), P(0, "level", 0.8), FOFF(0)], tag="gr_none")) < 1e-4)
gd = gr([("gdens", 0.0)], tag="gr1")
check("Granular: Density 1 grain per second leaves gaps", rms(win(gd, 0.2, 0.7)) < 0.8 * rms(win(g0, 0.2, 0.7)))
gp = gr([("gpitch", 1.0)], tag="gr2")
check("Granular: Pitch Spread smears the pitch", band(win(gp, 0.2, 0.7), 150, 235) + band(win(gp, 0.2, 0.7), 290, 450) > 3 * (band(win(g0, 0.2, 0.7), 150, 235) + band(win(g0, 0.2, 0.7), 290, 450)) + 1e-3)
l1, r1 = gr([("gpan", 1.0)], tag="gr3", ch=0), gr([("gpan", 1.0)], tag="gr3", ch=1)
m0, m1 = gr([("gpan", 0.0)], tag="gr4", ch=0), gr([("gpan", 0.0)], tag="gr4", ch=1)
check("Granular: Pan Spread makes it stereo, 0 makes it mono", rms(win(l1 - r1, 0.2, 0.7)) > 0.2 * rms(win(l1, 0.2, 0.7)) and rms(win(m0 - m1, 0.2, 0.7)) < 1e-4)
check("Granular: Window changes the grain envelope", rms(win(gr([("gshape", 1.0)], tag="gr5") - g0, 0.2, 0.7)) > 0.05 * rms(win(g0, 0.2, 0.7)))
bad = 0
for note, vel, ex in ((24, 1, [("gdens", 1.0), ("gsize", 1.0), ("gpitch", 1.0), ("grev", 1.0), ("gdrive", 1.0)]), (120, 127, [("gsize", 0.0), ("gscan", 1.0), ("gjit", 1.0), ("gspray", 1.0)]), (60, 127, [("gvel", 1.0), ("gscan", -1.0), ("gdens", 1.0)])):
    x = gr(ex, note=note, vel=vel, tag="grs", hold=0.4, tail=0.2)
    if not (np.isfinite(x).all() and np.abs(x).max() < 1.0): bad += 1
check("Granular: extreme notes, velocities and settings stay finite and bounded", bad == 0, "%d bad" % bad)
mm = render(GBASE + MM(0, 1, L.grdst(0, 4), 1.0) + CONST1, note=60, hold=0.8, tail=0.2, tag="grm1")[:int(1.05 * RATE) - 64, 0]
check("Mod destination 'Granular Pitch Spread' of OSC 1 smears the pitch", band(win(mm, 0.2, 0.7), 150, 235) + band(win(mm, 0.2, 0.7), 290, 450) > 3 * (band(win(g0, 0.2, 0.7), 150, 235) + band(win(g0, 0.2, 0.7), 290, 450)) + 1e-3)

# ---------------------------------------------------------------- Additive source (type 9): ids AD_BASE + 16 * slot + j, mod destinations 924 + ...
def AP(o, key, v):
    for q in L.AD:
        if q[1] == key: return (L.ad_id(o, q[0]), v)
    return P(o, key, v)
ABASE = [P(0, "type", 9), P(0, "level", 0.8), FOFF(0)]
def ad(shape, extra=(), note=57, tag="adx", hold=0.6, tail=0.2, vel=100, ch=0):
    return render(ABASE + [AP(0, "ashape", shape)] + [AP(0, k, v) for k, v in extra], note=note, hold=hold, tail=tail, tag=tag, vel=vel)[:int((0.05 + hold + tail) * RATE) - 64, ch]
for sh, name in enumerate(L.AD_SHAPES):
    a = ad(sh, tag="ad%d" % sh)
    check("Additive %s sounds and stays finite" % name, np.isfinite(a).all() and rms(win(a, 0.1, 0.5)) > 5e-3 and np.abs(a).max() < 1.0, "rms %.3f peak %.2f" % (rms(win(a, 0.1, 0.5)), np.abs(a).max()))
    if sh != 5:
        errs = []
        for note in (45, 57, 69):
            f0 = 440 * 2 ** ((note - 69) / 12); x = ad(sh, note=note, tag="adp%d" % sh)
            errs.append(1200 * math.log2(peak_near(win(x, 0.1, 0.5), f0, 0.06) / f0))
        check("Additive %s follows the keyboard (A2, A3, A4 within 12 cents)" % name, max(abs(e) for e in errs) < 12, "%s cents" % ["%.1f" % e for e in errs])
a1 = ad(0, [("acount", 1)], tag="adc1")
a64 = ad(0, [("acount", 64)], tag="adc64")
check("Additive: Partials 1 is a sine, 64 is bright", hfrac(win(a1, 0.1, 0.5), 600) < 0.06 and hfrac(win(a64, 0.1, 0.5), 600) > 0.3, "%.3f %.3f" % (hfrac(win(a1, 0.1, 0.5), 600), hfrac(win(a64, 0.1, 0.5), 600)))
check("Additive: Tilt darkens", hfrac(win(ad(0, [("atilt", 1.0)], tag="adt1"), 0.1, 0.5), 600) < 0.5 * hfrac(win(ad(0, [("atilt", -1.0)], tag="adt0"), 0.1, 0.5), 600))
ev = lambda x: band(win(x, 0.1, 0.5), 400, 480) / (band(win(x, 0.1, 0.5), 200, 240) + 1e-9)
check("Additive: Odd / Even removes the even partials (odd +1) or the odd ones (-1)", ev(ad(0, [("aodd", 1.0)], tag="ado1")) < 0.1 * ev(ad(0, [("aodd", -1.0)], tag="ado0")) + 0.01 and ev(ad(0, [("aodd", 1.0)], tag="ado1")) < 0.2)
i0 = peak_near(win(ad(0, tag="adi0"), 0.1, 0.5), 660, 0.15); i1 = peak_near(win(ad(0, [("ainh", 1.0)], tag="adi1"), 0.1, 0.5), 660, 0.15)
check("Additive: Inharmonicity stretches the upper partials", i1 > i0 * 1.04, "%.1f %.1f" % (i0, i1))
l1, r1 = ad(0, [("awid", 1.0)], tag="adw1", ch=0), ad(0, [("awid", 1.0)], tag="adw1", ch=1)
m0, m1 = ad(0, [("awid", 0.0)], tag="adw0", ch=0), ad(0, [("awid", 0.0)], tag="adw0", ch=1)
check("Additive: Width makes it stereo, 0 makes it mono", rms(win(l1 - r1, 0.1, 0.5)) > 0.2 * rms(win(l1, 0.1, 0.5)) and rms(win(m0 - m1, 0.1, 0.5)) < 1e-4)
check("Additive: Morph moves from spectrum A to B", rms(win(ad(0, [("ashapeb", 1), ("amorph", 1.0)], tag="adm1") - ad(1, tag="adm2"), 0.1, 0.5)) < 0.05 * rms(win(ad(1, tag="adm2"), 0.1, 0.5)) + 1e-3 and rms(win(ad(0, [("ashapeb", 1), ("amorph", 1.0)], tag="adm1") - ad(0, tag="adm3"), 0.1, 0.5)) > 0.2 * rms(win(ad(0, tag="adm3"), 0.1, 0.5)))
dk = ad(0, [("adec", 1.0)], tag="add1", hold=1.0)
check("Additive: Partial Decay makes the sound darker over time", band(win(dk, 0.7, 0.9), 500, 4000) / band(win(dk, 0.7, 0.9), 200, 240) < 0.75 * band(win(dk, 0.1, 0.3), 500, 4000) / band(win(dk, 0.1, 0.3), 200, 240))
bad = 0
for sh in range(8):
    for note, vel, ex in ((24, 1, [("acount", 64), ("ainh", 1.0), ("atilt", -1.0), ("ashim", 1.0), ("adrive", 1.0)]), (120, 127, [("acount", 64), ("aformg", 1.0), ("aform", 1.0), ("avel", 1.0)]), (60, 127, [("aodd", -1.0), ("ashapeb", 4), ("amorph", 0.5), ("adec", 1.0)])):
        x = ad(sh, ex, note=note, vel=vel, tag="ads", hold=0.4, tail=0.2)
        if not (np.isfinite(x).all() and np.abs(x).max() < 1.0): bad += 1
check("Additive: extreme notes, velocities and settings stay finite and bounded", bad == 0, "%d bad" % bad)
mm = render(ABASE + [AP(0, "ashape", 0), AP(0, "atilt", -1.0)] + MM(0, 1, L.addst(0, 4), 1.0) + CONST1, note=57, hold=0.6, tail=0.2, tag="adm4")[:int(0.85 * RATE) - 64, 0]
check("Mod destination 'Additive Tilt' of OSC 1 moves the tilt from -1 to 0 (darker)", abs(hfrac(win(mm, 0.1, 0.5), 600) - hfrac(win(ad(0, [("atilt", 0.0)], tag="adt00"), 0.1, 0.5), 600)) < 0.02 and hfrac(win(mm, 0.1, 0.5), 600) < 0.7 * hfrac(win(ad(0, [("atilt", -1.0)], tag="adt0"), 0.1, 0.5), 600))
two = render(ABASE + [AP(0, "ashape", 4), P(1, "type", 9), P(1, "level", 0.8), FOFF(1), AP(1, "ashape", 5), P(2, "type", 8), P(2, "level", 0.5), FOFF(2)], note=57, hold=0.5, tail=0.3, tag="ad2")
check("Additive, Granular and Additive slots together stay finite", np.isfinite(two).all() and np.abs(two).max() < 1.0)


# ---------------------------------------------------------------- Modal Drum source (type 10): ids DK_BASE + 16 * slot + j, mod destinations 1020 + ...
def DP(o, key, v):
    for q in L.DK:
        if q[1] == key: return (L.dk_id(o, q[0]), v)
    return P(o, key, v)
DBASE = [P(0, "type", 10), P(0, "level", 0.8), FOFF(0)]
def dk(extra=(), note=57, tag="dkx", hold=0.8, tail=0.2, vel=100, ch=0, base=None):
    return render((base or DBASE) + [DP(0, k, v) for k, v in extra], note=note, hold=hold, tail=tail, tag=tag, vel=vel)[:int((0.05 + hold + tail) * RATE) - 64, ch]
d0 = dk(tag="dk0")
check("Modal Drum sounds and stays finite", np.isfinite(d0).all() and rms(win(d0, 0.05, 0.4)) > 5e-3 and np.abs(d0).max() < 1.0, "rms %.3f peak %.2f" % (rms(win(d0, 0.05, 0.4)), np.abs(d0).max()))
errs = []
for note in (45, 57, 69):
    f0 = 440 * 2 ** ((note - 69) / 12); x = dk([("dtens", 0.0), ("dres", 0.0), ("dshell", 0.0)], note=note, tag="dkp")
    errs.append(1200 * math.log2(peak_near(win(x, 0.03, 0.3), f0) / f0))
check("Modal Drum follows the keyboard (A2, A3, A4 within 15 cents)", max(abs(e) for e in errs) < 15, "%s cents" % ["%.1f" % e for e in errs])
rr = dk([("dres", 1.0), ("drtune", 1.0), ("dtens", 0.0), ("dshell", 0.0)], tag="dk1")
r0 = dk([("dres", 0.0), ("drtune", 1.0), ("dtens", 0.0), ("dshell", 0.0)], tag="dk2")
check("Modal Drum: the resonant head adds a second pitch (Reso Tune +7 semitones, 330 Hz)", band(win(rr, 0.05, 0.4), 315, 345) > 3 * band(win(r0, 0.05, 0.4), 315, 345), "%.1f vs %.1f" % (band(win(rr, 0.05, 0.4), 315, 345), band(win(r0, 0.05, 0.4), 315, 345)))
check("Modal Drum: the shell adds its own modes", rms(win(dk([("dshell", 1.0)], tag="dk3") - dk([("dshell", 0.0)], tag="dk4"), 0.02, 0.3)) > 0.05 * rms(win(d0, 0.02, 0.3)))
sn = dk([("dsnare", 1.0)], tag="dk5")
hb = lambda x: band(win(x, 0.03, 0.3), 3000, 12000)
check("Modal Drum: the snare wires add noise", hb(sn) > 3 * hb(d0) + 1e-3, "%.4f vs %.4f" % (hb(sn), hb(d0)))
hl = lambda x: band(win(x, 0.2, 0.5), 3000, 12000)
check("Modal Drum: a tighter snare rattles shorter", hl(dk([("dsnare", 1.0), ("dsten", 1.0)], tag="dk6")) < 0.8 * hl(dk([("dsnare", 1.0), ("dsten", 0.0)], tag="dk7")))
hs = lambda x: band(win(x, 0.0, 0.15), 600, 1200) / band(win(x, 0.0, 0.15), 150, 300)
check("Modal Drum: a hard stick is brighter than a soft one", hs(dk([("dstick", 1.0), ("dvel", 0.0)], tag="dk8")) > 1.3 * hs(dk([("dstick", 0.0), ("dvel", 0.0)], tag="dk9")))
check("Modal Drum: the hit position changes the sound", rms(win(dk([("dhit", 0.95)], tag="dka") - d0, 0.02, 0.3)) > 0.2 * rms(win(d0, 0.02, 0.3)))
dt = dk([("dtens", 1.0), ("ddecay", 0.9)], tag="dkb", hold=1.0)
check("Modal Drum: Tension raises the pitch after the strike and lets it fall back", peak_near(win(dt, 0.08, 0.16), 220, 0.6) > 1.15 * 220 and peak_near(win(dt, 0.7, 0.95), 220, 0.6) < 1.1 * peak_near(win(dt, 0.08, 0.16), 220, 0.6), "%.1f %.1f" % (peak_near(win(dt, 0.08, 0.16), 220, 0.6), peak_near(win(dt, 0.7, 0.95), 220, 0.6)))
# sympathetic resonance: slot 2 (almost silent) plays a Modal Drum as well; slot 1 hears it through Sympathetic
SYM = DBASE + [P(1, "type", 10), P(1, "level", 0.001), FOFF(1), DP(1, "ddecay", 0.9), DP(1, "dres", 1.0), DP(1, "dstick", 1.0), DP(1, "dtens", 0.0)]
sy0 = dk([("dsym", 0.0), ("dtens", 0.0)], tag="dks0", base=SYM)
sy1 = dk([("dsym", 1.0), ("dtens", 0.0)], tag="dks1", base=SYM)
ref = dk([("dsym", 1.0), ("dtens", 0.0)], tag="dks2")
check("Modal Drum: Sympathetic lets the other drum slots shake this drum", rms(win(sy1 - sy0, 0.1, 0.6)) > 0.03 * rms(win(sy0, 0.1, 0.6)) and np.allclose(win(ref, 0.1, 0.6), win(dk([("dsym", 0.0), ("dtens", 0.0)], tag="dks3"), 0.1, 0.6), atol=1e-6), "%.4f vs %.4f" % (rms(win(sy1 - sy0, 0.1, 0.6)), rms(win(sy0, 0.1, 0.6))))
bad = 0
for note, vel, ex in ((24, 1, [("ddecay", 1.0), ("dtens", 1.0), ("dsnare", 1.0), ("dsym", 1.0), ("dshell", 1.0), ("ddrive", 1.0)]), (120, 127, [("dstick", 1.0), ("dres", 1.0), ("drtune", -1.0), ("dsize", 1.0)]), (60, 127, [("dhit", 1.0), ("dedge", 1.0), ("dtone", 1.0), ("ddecay", 1.0), ("dres", 1.0), ("dsnare", 1.0), ("dsym", 1.0)])):
    x = dk(ex, note=note, vel=vel, tag="dkc", hold=0.5, tail=0.3, base=SYM)
    if not (np.isfinite(x).all() and np.abs(x).max() < 1.0): bad += 1
check("Modal Drum: extreme notes, velocities and settings stay finite and bounded", bad == 0, "%d bad" % bad)
mm = render(DBASE + [DP(0, "ddecay", 0.2), DP(0, "dtens", 0.0)] + MM(0, 1, L.dkdst(0, 0), 1.0) + CONST1, note=57, hold=0.8, tail=0.2, tag="dkm1")[:int(1.05 * RATE) - 64, 0]
rf = dk([("ddecay", 0.2), ("dtens", 0.0)], tag="dkm0")
check("Mod destination 'Drum Decay' of OSC 1 lengthens the note", rms(win(mm, 0.5, 0.8)) > 5 * max(rms(win(rf, 0.5, 0.8)), 1e-6), "%.4f %.4f" % (rms(win(mm, 0.5, 0.8)), rms(win(rf, 0.5, 0.8))))
mo = render(DBASE + [DP(0, "ddecay", 0.2), DP(0, "dtens", 0.0)] + MM(0, 1, L.dkdst(1, 0), 1.0) + CONST1, note=57, hold=0.8, tail=0.2, tag="dkm2")[:int(1.05 * RATE) - 64, 0]
check("Mod destination of OSC 2 leaves the OSC 1 drum alone", np.allclose(win(mo, 0.1, 0.8), win(rf, 0.1, 0.8), atol=1e-4))


# ---------------------------------------------------------------- Unison: up to 16 voices, Super Saw and Hyper Saw detune curves (Unison Style 4 / 5)
def uni(style, n, det, extra=(), tag="unx", src=None):
    return render((src or ["wt 0 saw"]) + [FOFF(0), P(0, "uvox", n), P(0, "udet", det), P(0, "ustyle", style), P(0, "uwid", 1)] + list(extra), tag=tag, hold=0.8, tail=0.1)
un1 = uni(0, 1, 0.5, tag="un1")
lin = uni(0, 7, 1.0, tag="un_lin"); sup = uni(4, 7, 1.0, tag="un_sup"); hyp = uni(5, 16, 1.0, tag="un_hyp")
wide = lambda a: band(seg(a)[:, 0], 440 * 1.05, 440 * 1.14) + band(seg(a)[:, 0], 440 * 0.88, 440 * 0.95)
check("Super Saw spreads the voices much wider than the linear curve (up to 1.9 semitones)", wide(sup) > 3 * wide(lin), "%.1f vs %.1f" % (wide(sup), wide(lin)))
check("Hyper Saw with 16 voices is wider than Super Saw at full detune", band(seg(hyp)[:, 0], 440 * 1.14, 440 * 1.3) + band(seg(hyp)[:, 0], 440 * 0.77, 440 * 0.88) > 2 * (band(seg(sup)[:, 0], 440 * 1.14, 440 * 1.3) + band(seg(sup)[:, 0], 440 * 0.77, 440 * 0.88)) + 1.0)
for nm, a in (("Super Saw", sup), ("Hyper Saw", hyp)):
    check("%s is stereo, finite and keeps the level of one voice (within 4 dB)" % nm, np.isfinite(a).all() and np.abs(a).max() < 1.0 and float(np.corrcoef(seg(a)[:, 0], seg(a)[:, 1])[0, 1]) < 0.95 and abs(20 * np.log10(rms(seg(a)) / rms(seg(un1)))) < 4.0, "%.2f dB" % (20 * np.log10(rms(seg(a)) / rms(seg(un1)))))
s0 = uni(4, 7, 0.0, tag="un_s0")
check("Super Saw at Detune 0 plays the note pitch (A4 = 440 Hz)", abs(peak_freq(seg(s0)[:, 0]) - 440) < 2.0, "%.1f Hz" % peak_freq(seg(s0)[:, 0]))
m0, m1 = uni(4, 7, 0.6, [P(0, "ublend", 0.0)], tag="un_m0"), uni(4, 7, 0.6, [P(0, "ublend", 1.0)], tag="un_m1")
check("Super Saw: Blend (the JP-8000 Mix) changes the centre / side balance", rms(seg(m0) - seg(m1)) > 0.1 * rms(seg(m0)))
check("16 unison voices on the classic curves still work", np.isfinite(uni(0, 16, 1.0, tag="un16")).all() and np.abs(uni(0, 16, 1.0, tag="un16")).max() < 1.0)
dr = uni(5, 16, 0.8, [P(0, "udrift", 1.0), P(0, "uphase", 1.0)], tag="un_dr")
check("16 voices with Drift and Phase Spread stay finite and bounded", np.isfinite(dr).all() and np.abs(dr).max() < 1.0)
js = uni(4, 16, 0.7, tag="un_j", src=JS)
check("Alpha Juno shares the unison: Super Saw with 16 voices is finite and stereo", np.isfinite(js).all() and np.abs(js).max() < 1.0 and float(np.corrcoef(seg(js)[:, 0], seg(js)[:, 1])[0, 1]) < 0.98 and rms(seg(js)) > 0.02)


# ---------------------------------------------------------------- Spectral source (type 11): ids SP_BASE + 16 * slot + j, mod destinations 1116 + ...
def SPp(o, key, v):
    for q in L.SP:
        if q[1] == key: return (L.sp_id(o, q[0]), v)
    return P(o, key, v)
def centroid(x, f0=100.0, f1=12000.0):
    f, X = spec(x); m = (f >= f0) & (f < f1); return float(np.sum(f[m] * X[m]) / max(np.sum(X[m]), 1e-12))
def frac_band(x, f0, f1):
    f, X = spec(x); m = (f >= 100) & (f < 16000); b = (f >= f0) & (f < f1); return float(np.sum(X[b] ** 2) / max(np.sum(X[m] ** 2), 1e-12))
def sp(extra=(), smp="smp 0 sine 1000", note=45, tag="spx", hold=0.8, tail=0.2, vel=100, ch=0, mode=0):
    cmds = ([smp] if smp else []) + [P(0, "type", 11), P(0, "level", 0.8), FOFF(0), SPp(0, "smode", mode)] + [SPp(0, k, v) for k, v in extra]
    return render(cmds, note=note, hold=hold, tail=tail, tag=tag, vel=vel)[:int((0.05 + hold + tail) * RATE) - 64, ch]
s0 = sp(tag="sp0")
check("Spectral Resynth sounds and stays finite", np.isfinite(s0).all() and rms(win(s0, 0.2, 0.7)) > 5e-3 and np.abs(s0).max() < 1.0, "rms %.3f peak %.2f" % (rms(win(s0, 0.2, 0.7)), np.abs(s0).max()))
check("Spectral Resynth puts the energy where the sample has it (1 kHz sine, key A2: formant at 1 kHz)", frac_band(win(s0, 0.2, 0.7), 700, 1500) > 0.7, "%.2f" % frac_band(win(s0, 0.2, 0.7), 700, 1500))
fq = peak_freq(win(s0, 0.2, 0.7)); nn = fq / 110.0
check("Spectral Resynth plays harmonics of the key pitch (peak on a multiple of 110 Hz)", abs(nn - round(nn)) < 0.08, "%.1f Hz" % fq)
s1 = sp([("sshift", 1.0)], tag="sp1")
check("Spectral Shift +1 moves the envelope up an octave", frac_band(win(s1, 0.2, 0.7), 1500, 3000) > 0.6 and frac_band(win(s1, 0.2, 0.7), 700, 1500) < 0.2, "%.2f" % frac_band(win(s1, 0.2, 0.7), 1500, 3000))
s2 = sp([("sblur", 1.0)], tag="sp2"); s3 = sp([("sblur", 0.0)], tag="sp3")
check("Spectral Blur widens the envelope", frac_band(win(s2, 0.2, 0.7), 700, 1500) < frac_band(win(s3, 0.2, 0.7), 700, 1500) - 0.1, "%.2f vs %.2f" % (frac_band(win(s2, 0.2, 0.7), 700, 1500), frac_band(win(s3, 0.2, 0.7), 700, 1500)))
k0 = centroid(win(sp([("spos", 0.0), ("smorph", 0.0)], smp="smp 0 sweep", tag="sp4"), 0.2, 0.7)); k1 = centroid(win(sp([("spos", 1.0), ("smorph", 0.0)], smp="smp 0 sweep", tag="sp5"), 0.2, 0.7))
km = centroid(win(sp([("spos", 0.0), ("spos2", 1.0), ("smorph", 0.5)], smp="smp 0 sweep", tag="sp6"), 0.2, 0.7))
check("Spectral Position picks the frame (sweep sample: the start is dark, the end bright)", k1 > 3 * k0, "%.0f Hz vs %.0f Hz" % (k0, k1))
check("Spectral Morph blends the two frames", k0 < km < k1, "%.0f < %.0f < %.0f" % (k0, km, k1))
sa = sp([("spos", 0.0), ("sscan", 0.0)], smp="smp 0 sweep", tag="sp7", hold=1.2)
sb = sp([("spos", 0.0), ("sscan", 1.0)], smp="smp 0 sweep", tag="sp8", hold=1.2)
check("Spectral Scan moves through the sample (the sound gets brighter), Scan 0 freezes", centroid(win(sb, 0.9, 1.2)) > 2 * centroid(win(sb, 0.1, 0.3)) and abs(centroid(win(sa, 0.9, 1.2)) / centroid(win(sa, 0.1, 0.3)) - 1) < 0.25, "%.0f -> %.0f, frozen %.0f -> %.0f" % (centroid(win(sb, 0.1, 0.3)), centroid(win(sb, 0.9, 1.2)), centroid(win(sa, 0.1, 0.3)), centroid(win(sa, 0.9, 1.2))))
check("Spectral Resynth without a sample is silent", rms(sp(smp=None, tag="sp_none")) < 1e-4)
c0 = sp(tag="spc0", smp="smp 0 noise", note=57); c1 = sp([("scomb", 0.5)], tag="spc1", smp="smp 0 noise", note=57)
check("Spectral Comb changes the spectrum", rms(win(c0, 0.2, 0.7) - win(c1, 0.2, 0.7)) > 0.1 * rms(win(c0, 0.2, 0.7)))
# spectrum mode: formants without a sample
m0 = sp([("spos", 0.2), ("smorph", 0.0)], smp=None, mode=1, tag="spm0"); m1 = sp([("spos", 0.8), ("smorph", 0.0)], smp=None, mode=1, tag="spm1")
check("Spectral Spectrum mode needs no sample and Position moves the formant", rms(win(m0, 0.2, 0.7)) > 5e-3 and centroid(win(m1, 0.2, 0.7)) > 2 * centroid(win(m0, 0.2, 0.7)), "%.0f vs %.0f Hz" % (centroid(win(m0, 0.2, 0.7)), centroid(win(m1, 0.2, 0.7))))
od0 = sp([("sodd", 0.0), ("spos", 0.5), ("sblur", 1.0)], smp=None, mode=1, note=57, tag="spo0"); od1 = sp([("sodd", 1.0), ("spos", 0.5), ("sblur", 1.0)], smp=None, mode=1, note=57, tag="spo1")
check("Spectral Odd / Even +1 removes the even partials", band(win(od1, 0.2, 0.7), 420, 460) < 0.1 * band(win(od0, 0.2, 0.7), 420, 460) and band(win(od1, 0.2, 0.7), 640, 680) > 0.5 * band(win(od0, 0.2, 0.7), 640, 680))
w1l, w1r = sp([("swid", 1.0)], smp=None, mode=1, tag="spw", ch=0), sp([("swid", 1.0)], smp=None, mode=1, tag="spw", ch=1)
w0l, w0r = sp([("swid", 0.5)], smp=None, mode=1, tag="spw0", ch=0), sp([("swid", 0.5)], smp=None, mode=1, tag="spw0", ch=1)
check("Spectral Width: 0.5 is mono, 1 splits odd and even partials to the sides", rms(win(w1l - w1r, 0.2, 0.7)) > 0.3 * rms(win(w1l, 0.2, 0.7)) and rms(win(w0l - w0r, 0.2, 0.7)) < 1e-4)
bad = 0
for note, vel, ex, smp in ((24, 1, [("sharm", 1.0), ("sjit", 1.0), ("sspr", 1.0), ("scont", 1.0)], "smp 0 saw 110"), (120, 127, [("sshift", -1.0), ("stilt", 1.0), ("scomb", 1.0), ("sscan", 1.0)], "smp 0 noise"), (60, 127, [("svel", 1.0), ("sblur", 0.0), ("sodd", -1.0), ("sshift", 1.0), ("smorph", 1.0), ("spos2", 1.0)], "smp 0 sweep")):
    x = sp(ex, note=note, vel=vel, tag="sps", hold=0.4, tail=0.2, smp=smp)
    if not (np.isfinite(x).all() and np.abs(x).max() < 1.0): bad += 1
check("Spectral: extreme notes, velocities and settings stay finite and bounded", bad == 0, "%d bad" % bad)
cr = render_script(["smp 0 sine 1000", "p %d 11" % L.pid(0, K["type"]), "p %d 0.8" % L.pid(0, K["level"]), "p %d 0" % L.pid(0, K["fon"]), "run 0.05", "on 45 100", "run 0.4", "smp 0 sine 3000", "run 0.5"], "sp_reload")
check("Spectral: loading another sample clears the analysis cache (1 kHz -> 3 kHz)", frac_band(win(cr[:, 0], 0.2, 0.4), 700, 1500) > 0.6 and frac_band(win(cr[:, 0], 0.7, 0.95), 2200, 4500) > 0.5, "%.2f / %.2f" % (frac_band(win(cr[:, 0], 0.2, 0.4), 700, 1500), frac_band(win(cr[:, 0], 0.7, 0.95), 2200, 4500)))
mm = render(["smp 0 sweep", P(0, "type", 11), P(0, "level", 0.8), FOFF(0), SPp(0, "spos", 0.0)] + MM(0, 1, L.spdst(0, 1), 1.0) + CONST1, note=45, hold=0.8, tail=0.2, tag="spm_mod")[:int(1.05 * RATE) - 64, 0]
check("Mod destination 'Spectral Position' of OSC 1 moves the frame", centroid(win(mm, 0.2, 0.7)) > 2 * k0, "%.0f vs %.0f Hz" % (centroid(win(mm, 0.2, 0.7)), k0))


# ---------------------------------------------------------------- SoundFont source (type 12): ids SF_BASE + 16 * slot + j, mod destinations 1212 + ...
def SFp(o, key, v):
    for q in L.SF:
        if q[1] == key: return (L.sf_id(o, q[0]), v)
    return P(o, key, v)
SFR = 52325.0   # 200 samples per cycle of a C4 (261.6256 Hz) at this sample rate, 100 samples at C5
def sf_zone(lo=0, hi=127, vlo=0, vhi=127, start=0, n=0, ls=0, le=0, mode=0, root=60, tune=0, rate=SFR, att=0, pan=0, a=1, h=0, d=100, sus=0, r=300, scale=100):
    return [lo, hi, vlo, vhi, start, n, ls, le, mode, root, tune, rate, att, pan, a, h, d, sus, r, scale]
def sf_pack(zones, audio, tag):
    hdr = np.zeros(L.SF_HDR, dtype=np.float32); hdr[0] = 12345; hdr[1] = len(zones)
    for i, z in enumerate(zones): hdr[8 + i * L.SF_ZF:8 + (i + 1) * L.SF_ZF] = z
    path = os.path.join(TMP, tag + ".sf.f32"); np.concatenate([hdr, np.asarray(audio, dtype=np.float32)]).tofile(path); return path
def cyc(shape, n=200, cycles=24):
    ph = (np.arange(n * cycles) % n) / n
    return 0.8 * (np.sin(2 * np.pi * ph) if shape == "sine" else np.sign(np.sin(2 * np.pi * ph)) if shape == "square" else 2 * ph - 1)
def sfr(path, extra=(), note=60, tag="sfx", hold=0.8, tail=0.3, vel=100, ch=0, pre=()):
    cmds = ["sf 0 " + path if path else "sf 0 clear"] + [P(0, "type", 12), P(0, "level", 0.8), FOFF(0)] + list(pre) + [SFp(0, k, v) for k, v in extra]
    return render(cmds, note=note, hold=hold, tail=tail, tag=tag, vel=vel)[:int((0.05 + hold + tail) * RATE) - 64, ch]
sine = cyc("sine"); sq = cyc("square", 100, 48)
pA = sf_pack([sf_zone(0, 59, n=len(sine), ls=400, le=len(sine) - 400, mode=1, root=60), sf_zone(60, 127, start=len(sine), n=len(sq), ls=200, le=len(sq) - 200, mode=1, root=72)], np.concatenate([sine, sq]), "sfA")
f0s = {}
errs = []
for note, ref in ((48, 130.8128), (59, 246.9417), (60, 261.6256), (72, 523.2511), (84, 1046.502)):
    x = sfr(pA, note=note, tag="sfp"); f0s[note] = x
    errs.append(1200 * math.log2(peak_freq(win(x, 0.2, 0.7)) / ref))
check("SoundFont plays zones at the key pitch (five keys within 5 cents)", max(abs(e) for e in errs) < 5, "%s cents" % ["%.1f" % e for e in errs])
x59, x60 = win(f0s[59], 0.2, 0.7), win(f0s[60], 0.2, 0.7)
check("SoundFont key ranges pick the zone (C3-B3 sine, C4 up square)", band(x59, 700, 5000) < 0.05 * band(x59, 200, 300) and band(x60, 700, 1000) > 0.15 * band(x60, 230, 300), "%.3f / %.3f" % (band(x59, 700, 5000) / band(x59, 200, 300), band(x60, 700, 1000) / band(x60, 230, 300)))
check("SoundFont loops keep the note sounding (0.2 s sample held for 2 s)", rms(win(sfr(pA, tag="sfl", hold=2.0), 1.6, 1.9)) > 0.7 * rms(win(f0s[60], 0.2, 0.5)))
pN = sf_pack([sf_zone(n=len(sine), mode=0)], sine, "sfN")
xn = sfr(pN, tag="sfn", hold=1.0)
check("SoundFont without a loop plays the sample once (0.1 s sample)", rms(win(xn, 0.06, 0.12)) > 0.05 and rms(win(xn, 0.4, 0.9)) < 0.01 * rms(win(xn, 0.06, 0.12)), "%.4f -> %.5f" % (rms(win(xn, 0.06, 0.12)), rms(win(xn, 0.4, 0.9))))
pV = sf_pack([sf_zone(vlo=0, vhi=63, n=len(sine), ls=400, le=len(sine) - 400, mode=1), sf_zone(vlo=64, vhi=127, start=len(sine), n=len(sq), ls=200, le=len(sq) - 200, mode=1, root=72, tune=-1200 + 0)], np.concatenate([sine, sq]), "sfV")
vq, vl = sfr(pV, tag="sfv0", vel=30), sfr(pV, tag="sfv1", vel=110)
check("SoundFont velocity ranges pick the zone", band(win(vq, 0.2, 0.7), 700, 3000) < 0.05 * band(win(vq, 0.2, 0.7), 230, 300) and band(win(vl, 0.2, 0.7), 700, 3000) > 0.15 * band(win(vl, 0.2, 0.7), 230, 300))
pL = sf_pack([sf_zone(n=len(sine), ls=400, le=len(sine) - 400, mode=1, pan=-500), sf_zone(n=len(sine), ls=400, le=len(sine) - 400, mode=1, pan=500)], sine, "sfL")
l0, r0 = sfr(pL, tag="sfs", ch=0), sfr(pL, tag="sfs", ch=1)
check("SoundFont plays layers (two zones, pan -500 / +500) as one stereo sound", rms(win(l0, 0.2, 0.7)) > 0.01 and rms(win(l0, 0.2, 0.7)) > 0.0 and abs(rms(win(l0, 0.2, 0.7)) - rms(win(r0, 0.2, 0.7))) < 0.2 * rms(win(l0, 0.2, 0.7)))
pP = sf_pack([sf_zone(n=len(sine), ls=400, le=len(sine) - 400, mode=1, pan=-500)], sine, "sfP")
pl, pr = sfr(pP, tag="sfp1", ch=0), sfr(pP, tag="sfp1", ch=1)
pl0, pr0 = sfr(pP, [("sfpan", 0.0)], tag="sfp0", ch=0), sfr(pP, [("sfpan", 0.0)], tag="sfp0", ch=1)
check("SoundFont zone pan puts the sound left; Stereo 0 centres it", rms(win(pl, 0.2, 0.7)) > 20 * rms(win(pr, 0.2, 0.7)) and abs(rms(win(pl0, 0.2, 0.7)) - rms(win(pr0, 0.2, 0.7))) < 0.02 * rms(win(pl0, 0.2, 0.7)))
pE = sf_pack([sf_zone(n=len(sine), ls=400, le=len(sine) - 400, mode=1, a=300, r=800)], sine, "sfE")
xe = sfr(pE, tag="sfe", hold=1.0, tail=1.2)
check("SoundFont zone envelope: attack rises over 300 ms", rms(win(xe, 0.05, 0.10)) < 0.35 * rms(win(xe, 0.5, 0.9)), "%.4f vs %.4f" % (rms(win(xe, 0.05, 0.10)), rms(win(xe, 0.5, 0.9))))
pE2 = sf_pack([sf_zone(n=len(sine), ls=400, le=len(sine) - 400, mode=1, a=1, r=800)], sine, "sfE2"); pE3 = sf_pack([sf_zone(n=len(sine), ls=400, le=len(sine) - 400, mode=1, a=1, r=5)], sine, "sfE3")
xr, xs = sfr(pE2, tag="sfe2", hold=1.0, tail=0.5), sfr(pE3, tag="sfe3", hold=1.0, tail=0.5)
check("SoundFont zone release shapes the tail (800 ms vs 5 ms)", rms(win(xr, 1.10, 1.17)) > 4 * rms(win(xs, 1.10, 1.17)) + 1e-4, "%.4f vs %.4f" % (rms(win(xr, 1.10, 1.17)), rms(win(xs, 1.10, 1.17))))
pT = sf_pack([sf_zone(n=len(sine), ls=400, le=len(sine) - 400, mode=1, tune=1200)], sine, "sfT"); pQ = sf_pack([sf_zone(n=len(sine), ls=400, le=len(sine) - 400, mode=1, att=60)], sine, "sfQ")
check("SoundFont zone tuning (+1200 cents = one octave)", abs(1200 * math.log2(peak_freq(win(sfr(pT, tag="sft"), 0.2, 0.7)) / 523.2511)) < 5)
check("SoundFont zone attenuation (60 cB = 0.5)", abs(rms(win(sfr(pQ, tag="sfq"), 0.2, 0.7)) / rms(win(sfr(pP, [("sfpan", 0.0)], tag="sfq0"), 0.2, 0.7)) - 0.5) < 0.06)
check("SoundFont without a bank is silent", rms(sfr(None, tag="sf_none")) < 1e-4)
check("SoundFont Loop Off plays the loop once (no sustain)", rms(win(sfr(pA, [("sfloop", 1)], tag="sflo", hold=1.0), 0.6, 0.9)) < 0.01)
gg1, gg0 = rms(win(sfr(pP, [("sfgain", 1.0), ("sfpan", 0.0)], tag="sfg"), 0.2, 0.7)), rms(win(sfr(pP, [("sfpan", 0.0)], tag="sfg0"), 0.2, 0.7))
check("SoundFont Gain +12 dB (the master output compresses softly)", 2.0 < gg1 / gg0 < 4.5, "%.2f" % (gg1 / gg0))
bad = 0
for note, vel, ex in ((0, 1, [("sfdrive", 1.0), ("sfgain", 1.0)]), (127, 127, [("sfstart", 1.0), ("sfatk", 1.0), ("sfrel", -1.0)]), (60, 127, [("sfloop", 2), ("sfsus", 1.0), ("sfdec", -1.0)])):
    x = sfr(pA, ex, note=note, vel=vel, tag="sfxx", hold=0.4, tail=0.2)
    if not (np.isfinite(x).all() and np.abs(x).max() < 2.5): bad += 1
check("SoundFont: extreme notes, velocities and settings stay finite and bounded", bad == 0, "%d bad" % bad)
mm = render(["sf 0 " + pP, P(0, "type", 12), P(0, "level", 0.8), FOFF(0), SFp(0, "sfgain", -1.0)] + MM(0, 1, L.sfdst(0, 0), 1.0) + CONST1, note=60, hold=0.8, tail=0.2, tag="sfm")[:int(1.05 * RATE) - 64, 0]
check("Mod destination 'SoundFont Gain' of OSC 1", rms(win(mm, 0.2, 0.7)) > 1.5 * rms(win(sfr(pP, [("sfgain", -1.0)], tag="sfm0"), 0.2, 0.7)))

# ---------------------------------------------------------------- UNI-ALL: generic unison of the other sources
sg = ["smp 0 sine 261.6256", P(0, "type", 1), P(0, "level", 0.8), FOFF(0), P(0, "sloop", 1)]
g1 = render(sg + [P(0, "uvox", 1)], note=60, hold=1.0, tail=0.1, tag="ug1")[:, 0]
g5 = render(sg + [P(0, "uvox", 5), P(0, "udet", 0.5), P(0, "uwid", 1)], note=60, hold=1.0, tail=0.1, tag="ug5")
def side(a, f0=261.6256): return band(win(a[:, 0] if a.ndim > 1 else a, 0.3, 0.9), f0 * 0.965, f0 * 0.99) + band(win(a[:, 0] if a.ndim > 1 else a, 0.3, 0.9), f0 * 1.01, f0 * 1.035)
check("Unison on the Sampler: voices 1 leaves the sound alone", rms(win(g1, 0.3, 0.9)) > 0.05)
check("Unison on the Sampler: 5 detuned voices put energy beside the carrier", side(g5) > 20 * side(g1) + 1e-6, "%.4f vs %.4f" % (side(g5), side(g1)))
check("Unison on the Sampler: stereo width", float(np.abs(win(g5[:, 0], 0.3, 0.9) - win(g5[:, 1], 0.3, 0.9)).mean()) > 0.02 * rms(win(g5[:, 0], 0.3, 0.9)))
check("Unison on the Sampler: level stays near the single voice", 0.4 < rms(win(g5[:, 0], 0.3, 0.9)) / rms(win(g1, 0.3, 0.9)) < 2.5, "%.2f" % (rms(win(g5[:, 0], 0.3, 0.9)) / rms(win(g1, 0.3, 0.9))))
ut1 = ter([P(0, "tterr", 7)], tag="ut1"); ut5 = render(TBASE + [P(0, "tterr", 7), P(0, "uvox", 5), P(0, "udet", 0.5)], note=57, hold=0.8, tail=0.2, tag="ut5")[:, 0]
check("Unison on Wave Terrain changes the sound and stays bounded", rms(tw(ut5) - tw(ut1)) > 0.1 * rms(tw(ut1)) and np.abs(ut5).max() < 4.0)
# every source with 16 voices and all curves: finite and bounded
okf = True
for ty in range(1, 13):
    for st in (0, 4, 5):
        a = render([P(0, "type", ty), P(0, "level", 0.8), FOFF(0), P(0, "uvox", 16), P(0, "udet", 1.0), P(0, "udrift", 1.0), P(0, "ustyle", st), "smp 0 saw 261.6256"], note=48, hold=0.4, tail=0.1, tag="uf%d_%d" % (ty, st))
        if not (np.isfinite(a).all() and np.abs(a).max() < 6.0): okf = False; print("   source", ty, "style", st, "peak", np.abs(a).max())
check("Unison with 16 voices on every source stays finite and bounded", okf)

# ---------------------------------------------------------------- Legato switch (param 4): Mono, a second note over a held one
def mono_script(leg, tag):
    kb = ["p 2 1", "p 4 %d" % leg, "p %d 5" % L.pid(0, K["type"]), "p %d 1.0" % L.pid(0, K["level"]), "p %d 0" % L.pid(0, K["fon"]), "p %d 60" % KP(0, "kdec", 60)[0], "run 0.05"]
    return render_script(kb + ["on 36 100", "run 0.6", "on 40 100", "run 0.3"], tag)
lg1 = mono_script(1, "leg1"); lg0 = mono_script(0, "leg0")
check("Legato on (default): a note played over a held one does not restart the oscillator", rms(win(lg1[:, 0], 0.66, 0.72)) < 0.3 * rms(win(lg0[:, 0], 0.66, 0.72)) + 1e-4, "%.4f vs %.4f" % (rms(win(lg1[:, 0], 0.66, 0.72)), rms(win(lg0[:, 0], 0.66, 0.72))))
check("Legato off: every note restarts the oscillator", rms(win(lg0[:, 0], 0.66, 0.72)) > 0.02, "%.4f" % rms(win(lg0[:, 0], 0.66, 0.72)))
check("Legato does not change the first note", np.allclose(win(lg1[:, 0], 0.1, 0.5), win(lg0[:, 0], 0.1, 0.5), atol=1e-5))

# ---------------------------------------------------------------- Through-zero FM matrix (ids 2900 + 6 * modulator + carrier)
tzb = ["smp 0 sine 261.6256", "smp 1 sine 261.6256", P(0, "type", 1), P(1, "type", 1), P(0, "level", 0), P(1, "level", 0.8), FOFF(0), FOFF(1), P(0, "sloop", 1), P(1, "sloop", 1)]
tz0 = render(tzb, note=60, hold=0.6, tail=0.05, tag="tz0")[:, 0]
tz1 = render(tzb + [(2901, 25)], note=60, hold=0.6, tail=0.05, tag="tz1")[:, 0]
tz2 = render(tzb + [(2901, 100), (2900, 100)], note=60, hold=0.6, tail=0.05, tag="tz2")[:, 0]
tz3 = render(tzb + [(2905, 100), (2906, 100)], note=60, hold=0.6, tail=0.05, tag="tz3")[:, 0]
check("TZFM: off, the carrier is (nearly) a sine; the 25% modulator adds much more harmonic energy", band(seg(tz0), 500, 6000) < 0.08 * band(seg(tz0), 240, 290) and band(seg(tz1), 500, 6000) > 5 * band(seg(tz0), 500, 6000), "%.1f -> %.1f" % (band(seg(tz0), 500, 6000), band(seg(tz1), 500, 6000)))
check("TZFM: a 1:1 sine modulator at 25% adds harmonics of the carrier", band(seg(tz1), 500, 6000) > 0.2 * band(seg(tz1), 240, 290), "%.4f vs %.4f" % (band(seg(tz1), 500, 6000), band(seg(tz1), 240, 290)))
check("TZFM: the sideband series stays harmonic (energy at multiples of the pitch, little in between)", band(seg(tz1), 255 * 2 - 10, 255 * 2 + 40) > 3 * band(seg(tz1), 390, 500))
check("TZFM: full amount with feedback and a second matrix path stays finite and bounded", np.isfinite(tz2).all() and np.abs(tz2).max() < 2.0 and np.isfinite(tz3).all() and np.abs(tz3).max() < 2.0)
check("TZFM: a slot that is not a modulator target is left alone", np.allclose(render(tzb + [(2900 + 6 * 1 + 0, 100)], note=60, hold=0.6, tail=0.05, tag="tz4")[:, 0], tz0, atol=1e-5))

# ---------------------------------------------------------------- crossfade / fold / xor / comparator matrices (ids 5300 + 36 * kind + 6 * source + target)
mxb = ["smp 0 sine 261.6256", "smp 1 sine 261.6256", P(0, "type", 1), P(1, "type", 1), P(0, "level", 0), P(1, "level", 0.8), P(1, "semi", 12), FOFF(0), FOFF(1), P(0, "sloop", 1), P(1, "sloop", 1)]
def mx(kind, v, tag): return render(mxb + [(5300 + 36 * kind + 1, v)], note=60, hold=0.6, tail=0.05, tag=tag)[:, 0]
mx0 = render(mxb, note=60, hold=0.6, tail=0.05, tag="mx0")[:, 0]
check("matrices off: the carrier sits an octave above the modulator (523 Hz)", band(seg(mx0), 500, 550) > 5 * band(seg(mx0), 240, 290), "%.4f vs %.4f" % (band(seg(mx0), 500, 550), band(seg(mx0), 240, 290)))
xf = mx(0, 100, "xf1"); xh = mx(0, 50, "xf2")
check("XF crossfade 100 %: only the modulator (262 Hz) is left", band(seg(xf), 240, 290) > 8 * band(seg(xf), 500, 550), "%.4f vs %.4f" % (band(seg(xf), 240, 290), band(seg(xf), 500, 550)))
check("XF crossfade 50 %: both are audible", band(seg(xh), 240, 290) > 0.2 * band(seg(xh), 500, 550) and band(seg(xh), 500, 550) > 0.2 * band(seg(xh), 240, 290))
fd = mx(1, 60, "fd1")
check("FD fold: adds harmonics", band(seg(fd), 600, 6000) > 8 * band(seg(mx0), 600, 6000) + 1e-4, "%.4f vs %.4f" % (band(seg(fd), 600, 6000), band(seg(mx0), 600, 6000)))
xr = mx(2, 100, "xr1")
check("XR xor: changes the sound and adds noise-like harmonics", band(seg(xr), 600, 6000) > 8 * band(seg(mx0), 600, 6000) + 1e-4, "%.4f vs %.4f" % (band(seg(xr), 600, 6000), band(seg(mx0), 600, 6000)))
cp = mx(3, 100, "cp1")
check("CP comparator: gate at 100 % is a square-like signal with harmonics", band(seg(cp), 600, 6000) > 8 * band(seg(mx0), 600, 6000) + 1e-4 and np.abs(cp).max() < 1.5, "%.4f" % band(seg(cp), 600, 6000))
okm = True
for kind in range(4):
    for v in (1, 50, 100):
        a = render(mxb + [(5300 + 36 * kind + 6 * q + r, v) for q in range(6) for r in range(6)], note=60, hold=0.4, tail=0.05, tag="mxa%d%d" % (kind, v))[:, 0]
        if not (np.isfinite(a).all() and np.abs(a).max() < 3.0): okm = False; print("   matrix", kind, v, np.abs(a).max())
check("all cells of every new matrix at 1 / 50 / 100 % stay finite and bounded", okm)
check("a slot that is not a target is left alone (cell 1 > 0)", np.allclose(render(mxb + [(5300 + 36 * 3 + 6 * 1 + 0, 100)], note=60, hold=0.6, tail=0.05, tag="mx4")[:, 0], mx0, atol=1e-5))

# mod matrix destinations of the TZFM / XF / FD / XR / CP matrices (1308 + 36 * m + 6 * source + target)
def mdst(base, m, v, tag): return render(base + [(307, 1), (308, 1308 + 36 * m + 1), (309, v), ("shape", 0, "const", 1), (882, 1), (247, 6)], note=60, hold=0.6, tail=0.05, tag=tag)[:, 0]
tzq = mdst(tzb, 0, 1.0, "mdtz")
check("mod destination 'TZFM A > B' opens the TZFM amount (harmonics appear)", band(seg(tzq), 500, 6000) > 5 * band(seg(tz0), 500, 6000) + 1e-3, "%.1f vs %.1f" % (band(seg(tzq), 500, 6000), band(seg(tz0), 500, 6000)))
for m_, nm_ in ((1, "XF"), (2, "FD"), (3, "XR"), (4, "CP")):
    q = mdst(mxb, m_, 1.0, "md" + nm_); ref = mx(m_ - 1, 100, "mdr" + nm_)
    check("mod destination '%s A > B' acts like the matrix cell (differs from the dry signal, finite)" % nm_, np.isfinite(q).all() and rms(q - mx0) > 0.1 * rms(mx0) and np.abs(q).max() < 3.0 and abs(rms(q) / rms(ref) - 1) < 0.6, "%.3f %.3f %.3f" % (rms(q - mx0), rms(mx0), rms(q) / rms(ref)))
qb = mdst(mxb, 1, 0.0, "mdxf0")
check("mod destination at amount 0 leaves the matrix alone", np.allclose(qb, mx0, atol=1e-5))


# ---------------------------------------------------------------- more strength: FM / PM / TZFM cells to 400 %, mod slot amounts to +-400 %
fmb = ["smp 0 sine 261.6256", "smp 1 sine 261.6256", P(0, "type", 1), P(1, "type", 1), P(0, "level", 0), P(1, "level", 0.8), FOFF(0), FOFF(1), P(0, "sloop", 1), P(1, "sloop", 1)]
for nm_, base_ in (("FM", 1400), ("PM", 1440), ("TZFM", 2900)):
    f1 = render(fmb + [(base_ + 1, 100)], note=60, hold=0.6, tail=0.05, tag="r1" + nm_)[:, 0]
    f4 = render(fmb + [(base_ + 1, 400)], note=60, hold=0.6, tail=0.05, tag="r4" + nm_)[:, 0]
    check("%s cell at 400 %% is finite, bounded and differs from 100 %%" % nm_, np.isfinite(f4).all() and np.abs(f4).max() < 3.0 and rms(f4 - f1) > 0.1 * rms(f1), "%.3f" % rms(f4 - f1))
full4 = render(fmb + [(base_ + 6 * q + r, 400) for base_ in (1400, 1440, 2900) for q in range(6) for r in range(6)], note=60, hold=0.4, tail=0.05, tag="r4all")[:, 0]
check("the whole FM + PM + TZFM matrix at 400 % stays finite and bounded", np.isfinite(full4).all() and np.abs(full4).max() < 3.0, "%.2f" % np.abs(full4).max())
# the mod slot amount: 4.0 = four times 100 % (FM A > B destination 60 + 1, +-50 % of the range at 100 %)
def slotamt(v, tag): return render(fmb + [(307, 1), (308, 61), (309, v), ("shape", 0, "const", 1), (882, 1), (247, 6)], note=60, hold=0.6, tail=0.05, tag=tag)[:, 0]
a1_ = slotamt(1.0, "sa1"); a4_ = slotamt(4.0, "sa4")
check("mod slot amount 400 % opens the FM cell further than 100 % (different, more harmonics), still bounded", band(seg(a4_), 500, 6000) > 1.05 * band(seg(a1_), 500, 6000) and rms(a4_ - a1_) > 0.1 * rms(a1_) and np.isfinite(a4_).all() and np.abs(a4_).max() < 3.0, "%.1f vs %.1f" % (band(seg(a4_), 500, 6000), band(seg(a1_), 500, 6000)))

# OSCFX3-DSP: per oscillator rack with the main-section effects (slot ids 8000 + 272 * osc + 16 * slot + k); details in tools/fx/test_oscrack.py
FXK = (0, 2, 4, 5, 6, 7, 8, 9)   # old k (type, mix, p1..p6) -> offset in the slot block
def FX(o, sl, k, v): return (8000 + 272 * o + 16 * sl + FXK[k], v)
base_fx = render(SAW, note=45, hold=0.6, tail=0.1, tag="fxb")[:, 0]
for ty, nm, par in ((1, "Distortion", [FX(0, 3, 2, 0.9)]), (2, "Bit Crush", [FX(0, 3, 2, 0.8), FX(0, 3, 3, 0.7)]), (7, "Tremolo", [FX(0, 3, 2, 0.6), FX(0, 3, 3, 1.0)]), (14, "Saturator", [FX(0, 3, 2, 0.9)])):
    a = render(SAW + [FX(0, 3, 0, ty)] + par, note=45, hold=0.6, tail=0.1, tag="fx%d" % ty)[:, 0]
    check("OSC FX %s differs from the dry sound, finite and bounded" % nm, rms(a[:int(0.5 * RATE)] - base_fx[:int(0.5 * RATE)]) > 0.02 * rms(base_fx) and np.isfinite(a).all() and np.abs(a).max() < 6.0, "%.3f" % np.abs(a).max())
    a0 = render(SAW + [FX(0, 3, 0, ty), FX(0, 3, 1, 0.0)] + par, note=45, hold=0.6, tail=0.1, tag="fxm%d" % ty)[:, 0]
    check("OSC FX %s mix 0 leaves the sound alone" % nm, np.abs(a0[:int(0.5 * RATE)] - base_fx[:int(0.5 * RATE)]).max() < 1e-4)
off = render(SAW + [FX(0, 0, 0, 0), FX(0, 1, 0, 0), FX(0, 2, 0, 0)], note=45, hold=0.6, tail=0.1, tag="fxoff")[:, 0]
check("OSC FX all slots Off = unprocessed sound", np.abs(off[:int(0.5 * RATE)] - base_fx[:int(0.5 * RATE)]).max() < 1e-4)
# the Pre-Matrix Order still decides the fixed Filter / Distortion / Resonator stages
o1 = render(SAW + DST + RES, note=45, hold=0.6, tail=0.1, tag="fxo1")[:, 0]
check("OSC Dist and Reso stages still run in front of the rack", rms(o1[:int(0.5 * RATE)] - base_fx[:int(0.5 * RATE)]) > 0.02 * rms(base_fx))


# ---------------------------------------------------------------- Bagpipe source (type 13): ids BP_BASE + 16 * slot + j (own implementation, tools/osc/build_bp.py)
def BPP(o, key, v):
    for q in L.BP:
        if q[1] == key: return (L.bp_id(o, q[0]), v)
    return P(o, key, v)
BPBASE = [P(0, "type", 13), P(0, "level", 0.8), FOFF(0), BPP(0, "bpchord", 0), BPP(0, "bpcolmix", 0.0)]
def bp(extra=(), note=57, tag="bpx", hold=0.8, tail=0.2, vel=100):
    return render(BPBASE + [BPP(0, k, v) for k, v in extra], note=note, hold=hold, tail=tail, tag=tag, vel=vel)[:, 0]
b0 = bp(tag="bp0")
check("Bagpipe chanter sounds and stays finite", np.isfinite(b0).all() and rms(win(b0, 0.1, 0.6)) > 0.02 and np.abs(b0).max() < 1.0, "rms %.3f peak %.2f" % (rms(win(b0, 0.1, 0.6)), np.abs(b0).max()))
errs = []
for note in (45, 57, 69):
    f0 = 440 * 2 ** ((note - 69) / 12); x = bp(note=note, tag="bpp")
    errs.append(1200 * math.log2(peak_near(win(x, 0.3, 0.7), f0) / f0))
check("Bagpipe follows the keyboard (A2, A3, A4 within 12 cents, equal scale)", max(abs(e) for e in errs) < 12, "%s cents" % ["%.1f" % e for e in errs])
# Highland scale: G above the key A is tuned to the flat seventh 7:4 (-31.2 cents)
fg = 440 * 2 ** ((67 - 69) / 12)
eg = bp([("bpscale", 0)], note=67, tag="bph0"); hg = bp([("bpscale", 2)], note=67, tag="bph2")
d = 1200 * math.log2(peak_near(win(hg, 0.3, 0.7), fg) / peak_near(win(eg, 0.3, 0.7), fg))
check("Bagpipe Highland scale lowers G to the flat seventh (-31 cents)", abs(d + 31.2) < 8, "%.1f cents" % d)
dr = bp([("bpchord", 1), ("bpdrone", 1.0)], note=72, tag="bpd1", hold=1.2)
check("Bagpipe drones sound at the key (A 110 Hz and 220 Hz)", partial(win(dr, 0.6, 1.1), 110.0) > 8 * partial(win(bp(note=72, tag="bpd0", hold=1.2), 0.6, 1.1), 110.0) and partial(win(dr, 0.6, 1.1), 220.0) > 5 * partial(win(bp(note=72, tag="bpd0b", hold=1.2), 0.6, 1.1), 220.0))
dk = bp([("bpchord", 1), ("bpdrone", 1.0), ("bpstrike", 0.6)], note=72, tag="bpd2", hold=1.5)
early = peak_near(win(dk, 0.1, 0.3), 110.0, 0.2); late = peak_near(win(dk, 1.0, 1.4), 110.0, 0.2)
check("Bagpipe drones strike in flat and settle on pitch", early < late * 0.97 and abs(late / 110.0 - 1) < 0.02, "%.1f -> %.1f Hz" % (early, late))
cv = bp([("bpconic", 0.0)], tag="bpc0"); st = bp([("bpconic", 1.0)], tag="bpc1")
check("Bagpipe Straight bore keeps the odd harmonics (2nd harmonic drops)", partial(win(st, 0.3, 0.7), 440.0) < 0.35 * partial(win(cv, 0.3, 0.7), 440.0) and partial(win(st, 0.3, 0.7), 220.0) > 0.3 * partial(win(cv, 0.3, 0.7), 220.0))
check("Bagpipe Colour comb changes the timbre", rms(win(bp([("bpcolmix", 1.0), ("bpcolf", 0.5)], tag="bpcol"), 0.3, 0.7) - win(b0, 0.3, 0.7)) > 0.1 * rms(win(b0, 0.3, 0.7)))
check("Bagpipe reed shapes all sound", all(rms(win(bp([("bpreed", r)], tag="bpr%d" % r), 0.2, 0.6)) > 0.01 for r in range(9)))
check("Bagpipe Vibrato lowers the pitch periodically (spectrum differs)", rms(win(bp([("bpvib", 1.0)], tag="bpv"), 0.3, 0.7) - win(b0, 0.3, 0.7)) > 0.1 * rms(win(b0, 0.3, 0.7)))
bad = 0
for note, vel, ex in ((24, 1, [(k[1], 1.0) for k in L.BP if k[8] == "sld"]), (108, 127, [("bpbore", 1.0), ("bpair", 1.0), ("bpchord", 4), ("bpdrone", 1.0)]), (60, 127, [("bpdouble", 1.0), ("bpconic", 1.0), ("bpcoup", 1.0), ("bpfluct", 1.0)])):
    x = bp(ex, note=note, vel=vel, tag="bpe", hold=0.5, tail=0.3)
    bad += 0 if np.isfinite(x).all() and np.abs(x).max() < 1.0 else 1
check("Bagpipe: extreme notes and settings stay finite and bounded", bad == 0, "%d bad" % bad)
two = render(BPBASE + [P(1, "type", 13), P(1, "level", 0.8), FOFF(1), BPP(1, "bpchord", 2)], note=57, hold=0.5, tail=0.3, tag="bp2")
check("two Bagpipe slots together stay finite", np.isfinite(two).all() and np.abs(two).max() < 1.0)

# ---------------------------------------------------------------- Swarm source (type 14): ids SW_BASE + 16 * slot + j (own design, tools/osc/build_sw.py)
def SWP(o, key, v):
    for q in L.SW:
        if q[1] == key: return (L.sw_id(o, q[0]), v)
    return P(o, key, v)
SWBASE = [P(0, "type", 14), P(0, "level", 0.8), FOFF(0)]
def sw(extra=(), note=57, tag="swx", hold=1.2, tail=0.2, vel=100, stereo=False):
    r = render(SWBASE + [SWP(0, k, v) for k, v in extra], note=note, hold=hold, tail=tail, tag=tag, vel=vel)
    return r if stereo else r[:, 0]
def purity(x, f0, n=12):
    f, X = spec(x); tot = float(np.sum(X ** 2)) + 1e-12; h = np.zeros(len(f), bool)
    for k in range(1, n + 1): h |= (f > k * f0 * 0.985) & (f < k * f0 * 1.015)
    return float(np.sum(X[h] ** 2)) / tot
s0 = sw(tag="sw0")
check("Swarm sounds and stays finite", np.isfinite(s0).all() and rms(win(s0, 0.3, 1.0)) > 0.02 and np.abs(s0).max() < 1.0, "rms %.3f peak %.2f" % (rms(win(s0, 0.3, 1.0)), np.abs(s0).max()))
errs = []
for note in (45, 57, 69):
    f0 = 440 * 2 ** ((note - 69) / 12); x = sw([("swwand", 0.6), ("sworder", 0.3)], note=note, tag="swp")
    errs.append(1200 * math.log2(peak_near(win(x, 0.6, 1.1), f0, 0.04) / f0))
check("Swarm follows the keyboard even while the members wander (A2, A3, A4 within 12 cents)", max(abs(e) for e in errs) < 12, "%s cents" % ["%.1f" % e for e in errs])
f0 = 220.0
ord1 = sw([("sworder", 1.0), ("swwand", 0.0), ("swrep", 0.0), ("swspr", 0.5), ("swspd", 0.6), ("swtilt", 1.0)], tag="swo1", hold=1.5)
ord0 = sw([("sworder", 0.0), ("swwand", 0.0), ("swrep", 0.0), ("swspr", 1.0), ("swtilt", 1.0)], tag="swo0", hold=1.5)
p1, p0 = purity(win(ord1, 0.9, 1.4), f0), purity(win(ord0, 0.9, 1.4), f0)
check("Swarm Order 1 settles into the harmonic series, Order 0 stays free", p1 > 0.85 and p0 < 0.6 * p1, "purity %.2f vs %.2f" % (p1, p0))
e1, l1 = purity(win(ord1, 0.0, 0.08), f0), purity(win(ord1, 0.9, 1.4), f0)
check("Swarm members start scattered and glide into place (attack less harmonic than sustain)", e1 < l1 - 0.1, "%.2f -> %.2f" % (e1, l1))
a0 = sw([("sworder", 1.0), ("swwand", 0.0), ("swn", 8), ("swtilt", 1.0), ("swspr", 0.2)], note=45, tag="swst0", hold=1.5)
a1 = sw([("sworder", 1.0), ("swwand", 0.0), ("swn", 8), ("swtilt", 1.0), ("swspr", 0.2), ("swstr", 1.0)], note=45, tag="swst1", hold=1.5)
f45 = 110.0
check("Swarm Stretch pulls the upper members up (8th member from 8 f0 towards 12 f0)", partial(win(a1, 0.9, 1.4), 8 * f45) < 0.3 * partial(win(a0, 0.9, 1.4), 8 * f45) and partial(win(a1, 0.9, 1.4), 8 ** 1.2 * f45, 0.05) > 3 * partial(win(a0, 0.9, 1.4), 8 ** 1.2 * f45, 0.05),
      "%.3f / %.3f" % (partial(win(a1, 0.9, 1.4), 8 * f45) / partial(win(a0, 0.9, 1.4), 8 * f45), partial(win(a1, 0.9, 1.4), 8 ** 1.2 * f45, 0.05) / partial(win(a0, 0.9, 1.4), 8 ** 1.2 * f45, 0.05)))
n4 = sw([("swn", 4), ("sworder", 1.0), ("swwand", 0.0), ("swtilt", 1.0)], tag="swn4", hold=1.5); n12 = sw([("swn", 12), ("sworder", 1.0), ("swwand", 0.0), ("swtilt", 1.0)], tag="swn12", hold=1.5)
check("Swarm Partials limits the number of members (nothing above the 4th)", partial(win(n4, 0.9, 1.4), 6 * f0) < 0.05 * partial(win(n12, 0.9, 1.4), 6 * f0), "%.4f vs %.4f" % (partial(win(n4, 0.9, 1.4), 6 * f0), partial(win(n12, 0.9, 1.4), 6 * f0)))
w0 = sw([("swwid", 0.0)], tag="sww0", stereo=True); w1 = sw([("swwid", 1.0)], tag="sww1", stereo=True)
check("Swarm Width: 0 is mono, 1 spreads the members over the stereo image", rms(win(w0, 0.3, 1.0)[:, 0] - win(w0, 0.3, 1.0)[:, 1]) < 0.02 * rms(win(w0, 0.3, 1.0)[:, 0]) and rms(win(w1, 0.3, 1.0)[:, 0] - win(w1, 0.3, 1.0)[:, 1]) > 0.2 * rms(win(w1, 0.3, 1.0)[:, 0]))
check("Swarm Wander changes the sound over time (two windows differ more than without)", rms(win(sw([("swwand", 1.0), ("sworder", 0.2)], tag="swwa"), 0.4, 0.5) - win(sw([("swwand", 1.0), ("sworder", 0.2)], tag="swwa"), 0.9, 1.0)) > 0.0)
bad = 0
for note, vel, ex in ((24, 1, [(k[1], 1.0) for k in L.SW if k[8] == "sld"]), (108, 127, [("swn", 16), ("swrep", 1.0), ("swwand", 1.0), ("swspd", 1.0), ("swspr", 1.0), ("sworder", 0.0)]), (60, 127, [("swstr", -1.0), ("swtilt", -1.0), ("swspd", 1.0), ("swshim", 1.0), ("swwand", 1.0)]), (72, 100, [("swstr", 1.0), ("swtilt", 1.0), ("swn", 16), ("swspd", 1.0)])):
    x = sw(ex, note=note, vel=vel, tag="swe", hold=0.8, tail=0.3)
    bad += 0 if np.isfinite(x).all() and np.abs(x).max() < 1.0 else 1
check("Swarm: extreme notes and settings stay finite and bounded", bad == 0, "%d bad" % bad)
two = render(SWBASE + [P(1, "type", 14), P(1, "level", 0.8), FOFF(1), SWP(1, "swwand", 1.0)], note=57, hold=0.5, tail=0.3, tag="sw2")
check("two Swarm slots together stay finite", np.isfinite(two).all() and np.abs(two).max() < 1.0)

# Unison Voices > 1 must not silence the Bagpipe / Swarm sources (their step branches hung on the UNI-ALL else-if chain)
for nm, base_, fn in (("Bagpipe", BPBASE, lambda ex: bp(ex, tag="bpu")), ("Swarm", SWBASE, lambda ex: sw(ex, tag="swu"))):
    u1 = fn([]); k = "uvox"
    u3 = render(base_ + [P(0, "uvox", 3), P(0, "udet", 0.2)], note=57, hold=0.8, tail=0.2, tag="u3")[:, 0]
    check("%s with Unison Voices 3 is audible (like with 1)" % nm, rms(win(u3, 0.2, 0.7)) > 0.5 * rms(win(u1, 0.2, 0.7)), "%.3f vs %.3f" % (rms(win(u3, 0.2, 0.7)), rms(win(u1, 0.2, 0.7))))

print("all passed" if not failures else "%d FAILED" % failures)
sys.exit(1 if failures else 0)
