#!/usr/bin/env python3
"""UI side of tools/osc/remove_sources.py: patch/index.js and tools/osc/layout.py.  Removed names become "" (the menus hide empty names), the numbers stay."""
import json, os, re, subprocess
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
p = os.path.join(ROOT, "patch", "index.js"); s = open(p).read()
if "WG_MODELS" not in s: raise SystemExit("already applied")
# mod destination names
m = re.search(r"const MOD_DST = (\[.*?\]);\n", s, re.S)
D = json.loads(m.group(1))
rng = [(258 + 31 * o, 258 + 31 * o + 15) for o in range(6)] + [(636, 731), (1020, 1115)]
for a, b in rng:
    for i in range(a, b + 1): D[i] = ""
# the "Param ..." destinations of the removed parameters: by name
for i, n in enumerate(D):
    if re.match(r"OSC \d (Physical|Waveguide|Drum) ", n): D[i] = ""
s = s.replace(m.group(0), "const MOD_DST = " + json.dumps(D, ensure_ascii=False) + ";\n")
# source names
s = s.replace('"Physical", "Alpha Juno", "Kick", "Waveguide", "JP-8080", "Granular", "Additive", "Modal Drum", "Spectral"', '"", "Alpha Juno", "Kick", "", "JP-8080", "Granular", "Additive", "", "Spectral"')
# parameter specs
ids = set(1700 + 32 * o + j for o in range(6) for j in range(16)) | set(range(2200, 2296)) | set(range(2600, 2696))
out = []; n = 0
for l in s.split("\n"):
    mm = re.match(r"    \[(\d+), ", l)
    if mm and int(mm.group(1)) in ids: n += 1; continue
    out.append(l)
s = "\n".join(out)
# WG_MODELS stays: the WebView fallback UI of the old panels still refers to it
open(p, "w").write(s); print("specs removed:", n)
p = os.path.join(ROOT, "tools", "osc", "layout.py"); s = open(p).read()
s = s.replace('"Physical", "Alpha Juno", "Kick", "Waveguide", "JP-8080", "Granular", "Additive", "Modal Drum", "Spectral"', '"", "Alpha Juno", "Kick", "", "JP-8080", "Granular", "Additive", "", "Spectral"')
open(p, "w").write(s)
