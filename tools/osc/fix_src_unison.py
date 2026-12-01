#!/usr/bin/env python3
"""Moves the step branches of the Bagpipe (type 13) and Swarm (type 14) sources in front of the UNI-ALL block.  They were appended behind it, so they hung on its else-if chain:
with Unison Voices > 1 the generic unison ran instead and the source stayed silent.  Idempotent.  Usage: fix_src_unison.py [patch.cmajor]"""
import os, re, sys
P = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "patch", "Eisenpuls_Synth.cmajor")
s = open(P).read()
anchor = "                    if (ty != 0 && ty != 4 && uniCnt.at (o) > 1)   // UNI-ALL"
assert s.count(anchor) == 1
i = s.index(anchor); moved = 0; blocks = []
for t, fn in ((13, "bpStep"), (14, "swStep")):
    pat = re.compile(r"\n                    else if \(ty == %d\)\n                    \{\n[^{}]*%s[^{}]*\}\n" % (t, fn))
    m = pat.search(s)
    if m and m.start() > i:
        blocks.append(m.group(0).lstrip("\n")); s = s[:m.start()] + s[m.end():]; moved += 1
if moved:
    i = s.index(anchor); s = s[:i] + "".join(b + "\n" for b in blocks) + s[i:]
open(P, "w").write(s); print("moved", moved, "branches")
