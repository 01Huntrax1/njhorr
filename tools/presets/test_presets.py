#!/usr/bin/env python3
"""Factory presets: every parameter id exists and is in range, and every preset renders in the DSP host: finite, audible, not clipping.
python3 tools/presets/test_presets.py --host <dsp_host> [--dir presets]"""
import argparse, glob, json, os, re, subprocess, sys, tempfile
import numpy as np
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
ap = argparse.ArgumentParser(); ap.add_argument("--host", required=True); ap.add_argument("--dir", default=os.path.join(ROOT, "presets")); args = ap.parse_args()
g = open(os.path.join(ROOT, "native_ui", "NjoData.gen.cpp")).read(); SP = {}
for m in re.finditer(r'Spec \{ (\d+), NJ_S\("([^"]*)"\), (-?[\d.e+-]+), (-?[\d.e+-]+)', g): SP[int(m.group(1))] = (m.group(2), float(m.group(3)), float(m.group(4)))
TMP = tempfile.mkdtemp(prefix="presets"); RATE = 48000; fails = 0
def check(n, ok, x=""):
    global fails; print(("PASS " if ok else "FAIL ") + n + (("  (" + x + ")") if x else "")); fails += (not ok)
files = sorted(glob.glob(os.path.join(args.dir, "**", "*.njopreset"), recursive=True))
check("presets found", len(files) >= 10, "%d" % len(files))
names = set()
for f in files:
    r = json.load(open(f)); nm = os.path.relpath(f, args.dir)
    ok = r["format"] == "njohrr-preset" and r["name"] == os.path.splitext(os.path.basename(f))[0] and nm not in names; names.add(nm)
    bad = [k for k, v in r["params"].items() if int(k) not in SP or not (SP[int(k)][1] - 1e-6 <= v <= SP[int(k)][2] + 1e-6)]
    check("%s: format, name, parameters in range" % nm, ok and not bad, str(bad[:3]))
    sc = os.path.join(TMP, "p.txt"); out = os.path.join(TMP, "p.f32")
    with open(sc, "w") as h:
        if "wt0" in r["refs"]: h.write("wt 0 saw\n")
        for k in sorted(r["params"], key=int): h.write("p %s %r\n" % (k, r["params"][k]))
        h.write("run 0.1\non 57 100\nrun 1.6\noff 57\nrun 0.5\n")
    subprocess.run([args.host, sc, out], check=True)
    a = np.fromfile(out, dtype=np.float32).reshape(-1, 2).astype(np.float64)
    seg = a[int(0.15 * RATE):int(1.0 * RATE)]; rms = float(np.sqrt(np.mean(seg ** 2))); pk = float(np.abs(a).max())
    check("%s: renders (finite, audible, no clipping)" % nm, np.isfinite(a).all() and rms > 0.005 and pk < 1.0, "rms %.3f peak %.2f" % (rms, pk))
sys.exit(1 if fails else 0)
