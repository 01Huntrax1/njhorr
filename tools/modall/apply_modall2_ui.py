#!/usr/bin/env python3
"""patch/index.js: the parameters of tools/modall/ids2.json become modulation destinations 5668 + k (names, groups, knob drop targets).  Idempotent."""
import os, re, json
HERE = os.path.dirname(os.path.abspath(__file__)); P = os.path.join(HERE, "..", "..", "patch", "index.js")
s = open(P).read(); ids = json.load(open(os.path.join(HERE, "ids2.json"))); FIRST = 5668
def grp(n):
    t = n.split()
    if t[0] == "OSC": return "Param OSC %s Swarm" % t[1]
    if t[0] == "Table": return "Param Table EQ"
    if t[0] == "Main": return "Param Main FX " + t[2]
    return "Param " + " ".join(t[:4])
m = re.search(r"const MOD_DST = (\[.*?\]);\n", s); d = json.loads(m.group(1))
if len(d) > FIRST: print("already applied"); raise SystemExit
assert len(d) == FIRST
d += [r[1] for r in ids]
s = s[:m.start(1)] + json.dumps(d) + s[m.end(1):]
m = re.search(r"const MOD_DST_GROUPS = (\[.*?\]);\n", s); g = json.loads(m.group(1)); last = None
for k, r in enumerate(ids):
    gl = grp(r[1])
    if gl != last: g.append([FIRST + k, gl]); last = gl
s = s[:m.start(1)] + json.dumps(g) + s[m.end(1):]
m = re.search(r"const MOD_TARGET = (\{.*?\});", s); t = json.loads(m.group(1)); n = 0
for k, r in enumerate(ids):
    if str(r[0]) not in t: t[str(r[0])] = [FIRST + k, 0.5]; n += 1
s = s[:m.start(1)] + json.dumps(t) + s[m.end(1):]
open(P, "w").write(s); print("ok", len(ids), "dests,", len(g), "groups,", n, "new drop targets")
