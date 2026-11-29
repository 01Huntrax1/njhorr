#!/usr/bin/env python3
"""Adds the Swarm source (Source type 14) to patch/index.js: source name, spec rows 4800.., fallback UI section and display line. One-shot; refuses to run twice."""
import json, os, re, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import layout as L
P = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "..", "..", "patch", "index.js")
s = open(P).read()
if "SW_K" in s: raise SystemExit("already applied")
def rep(old, new, count=1):
    global s
    assert s.count(old) == count, (old[:90], s.count(old))
    s = s.replace(old, new)
OLD = json.dumps(L.SRC_TYPES[:-1])
n = s.count(OLD); assert n == 7, n
s = s.replace(OLD, json.dumps(L.SRC_TYPES))
s, k = re.subn(r'(\[\d+, "OSC \d Source", 0, )13(, 0, "", "sel")', r'\g<1>14\2', s); assert k == 6, k
rep('Math.max(0, Math.min(13, Math.round(this.oscVal(o, "type"))))', 'Math.max(0, Math.min(14, Math.round(this.oscVal(o, "type"))))')
rep("const BP_BASE = ", "const SW_BASE = %d, SW_STRIDE = %d;\nconst SW_K = %s;\nconst swId = (o, key) => SW_BASE + SW_STRIDE * o + SW_K[key];\nconst BP_BASE = " % (L.SW_BASE, L.SW_STRIDE, json.dumps({p[1]: p[0] for p in L.SW})))
rows = []
for o in range(L.OSC_COUNT):
    for p in L.SW:
        j, key, label, short, lo, hi, init, unit, kind, labels = p
        rows.append("    [%d, %s, %s, %s, %s, %s, %s, %s, 1, %s, null]" % (L.sw_id(o, j), json.dumps("OSC %d %s" % (o + 1, label)), lo, hi, init, json.dumps(unit), json.dumps(kind), json.dumps(labels), json.dumps(short)))
i = s.index("const OSC_SPEC_ROWS = ["); j = s.index("\n];", i)
k = s.rfind("\n    //", i, j)
if k > 0 and s[k:j].strip().startswith("//") and "\n" not in s[k + 1:j].strip(): j = k   # keep a trailing marker comment last
s = s[:j].rstrip().rstrip(",") + ",\n" + ",\n".join(rows) + s[j:]
rep("        const bx = key => this.controlHTML(bpId(o, key), true);\n", "        const bx = key => this.controlHTML(bpId(o, key), true);\n        const swx = key => this.controlHTML(swId(o, key), true);\n")
rep('            ${sh("13", [', '            ${sh("14", [' + ", ".join('"%s"' % p[1] for p in L.SW) + '].map(swx).join(""), "cgrid o-g3 o-pl")}\n            ${sh("13", [')
rep("        } else if (type === 13) {", '        } else if (type === 14) {\n            if (info) info.textContent = "SWARM / HARMONIC ATTRACTOR";\n        } else if (type === 13) {')
open(P, "w").write(s)
print("ok")
