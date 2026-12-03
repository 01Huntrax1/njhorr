#!/usr/bin/env python3
"""Removes three sources from the DSP (patch/Eisenpuls_Synth.cmajor): Physical (source 3), Waveguide (6) and Modal Drum (10).
The source numbers and the mod destination numbers stay reserved (presets keep their meaning): destinations of removed parameters become no-ops.
Kept because others use them: phyP / phySet (Alpha Juno uses j 16..30), phyRat / phyAmpExp (Resonator), wgLpDelay / wgLpGain (Waveguide effect)."""
import re, sys, os
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
P = os.path.join(ROOT, "patch", "Eisenpuls_Synth.cmajor")
L = open(P).read().split("\n")
def find(tag, kind):
    r = [i for i, l in enumerate(L) if l.strip() == "// %s-%s" % (tag, kind)]
    return r
def cut(a, b):   # delete L[a..b] (inclusive)
    del L[a:b + 1]
def block(tag):
    b, e = find(tag, "BEGIN"), find(tag, "END")
    assert len(b) == 1 and len(e) == 1, (tag, b, e)
    return b[0], e[0]
if find("WG-DSP", "BEGIN") == []: raise SystemExit("already applied")
# 1. whole blocks (from the end of the file to the start so that indices stay valid)
for tag in ["PHYS-DSP", "DK-DSP", "WG-DSP"]:
    pass
# WG-DSP: keep wgLpDelay / wgLpGain, wgP is not needed
b, e = block("WG-DSP")
lp = ["    // WGLP-BEGIN", "    // phase delay (samples) and gain of the one-pole low-pass y = (1 - a) x + a y1 at w = 2 pi f / fs (the Waveguide effect uses them)"]
i0 = next(i for i in range(b, e) if L[i].startswith("    float wgLpDelay"))
i1 = next(i for i in range(i0, e) if L[i].startswith("    float wgLpGain"))
lp += L[i0:i1 + 5]; lp.append("    // WGLP-END")
cut(b, e); L[b:b] = lp
b, e = block("DK-DSP"); cut(b, e)
# PHYS-DSP: remove phyNoteOn, phyCoefs, phyStep (the source), keep phyP, phyRat, phyAmpExp, phySet, phq (Alpha Juno)
b, e = block("PHYS-DSP")
def func_range(name):
    s = next(i for i in range(b, e) if re.match(r"    (void|float|float<2>) %s \(" % name, L[i]))
    # include preceding comment lines
    while L[s - 1].strip().startswith("//"): s -= 1
    j = s
    while not L[j].startswith("    }"): j += 1
    return s, j
for name in ["phyStep", "phyCoefs", "phyNoteOn"]:
    s, j = func_range(name); del L[s:j + 1]; b, e = block("PHYS-DSP")
# 2. declarations and handlers
for tag in ["WG-DECL", "WG-HAND", "WG-VOICE", "WG-INIT", "DK-DECL", "DK-HAND", "DK-VOICE", "DK-INIT"]:
    b, e = block(tag); cut(b, e)
for tag in ["PHYS-DECL", "PHYS-HAND"]:
    b, e = block(tag)
    keep = []
    for l in L[b:e + 1]:
        m = re.search(r"param(\d+)\b", l)
        if m and 1700 <= int(m.group(1)) < 1892 and (int(m.group(1)) - 1700) % 32 < 16: continue   # Physical j 0..15 of the six slots
        keep.append(l)
    L[b:e + 1] = keep
# 3. calls
txt = "\n".join(L)
def sub(pat, rep="", flags=0, count=1):
    global txt
    txt, n = re.subn(pat, rep, txt, flags=flags)
    assert n == count, (pat, n)
sub(r"\n                phyNoteOn \(v, o\);")
sub(r"\n                wgNoteOn \(v, o\);")
sub(r"\n                dkNoteOn \(v, o\);")
sub(r"\n                    else if \(ty == 3\)\n                    \{\n                        sL = phyStep \(i, o, freq\);\n                        sR = sL;\n                    \}")
sub(r"\n                    else if \(ty == 6\)\n                    \{\n                        sL = wgStep \(i, o, freq\);\n                        sR = sL;\n                    \}", count=2)
sub(r"\n\n                    else if \(ty == 10\)\n                    \{\n                        sL = dkStep \(i, o, freq\);\n                        sR = sL;\n                    \}")
sub(r"\n            for \(int dq = 0; dq < 6; \+\+dq\)   // Modal Drum sympathetic bus.*?\n            \}\n", "\n", flags=re.S)
# 4. mod destinations of the removed parameters do nothing now
def nop(m):
    kind, j = m.group(2), int(m.group(4))
    if kind == "phy" and j >= 16: return m.group(0)
    return "void modp%s (float v) { }" % m.group(1)
txt, n = re.subn(r"void modp(\d+) \(float v\) \{ (phy|wg|dk)Set \((\d+), (\d+), v\); \}", lambda m: nop(re.match(r"(\d+) \(float v\) \{ ()", "")) if False else None, txt) if False else (txt, 0)
def nop2(m):
    d, kind, o, j = m.group(1), m.group(2), int(m.group(3)), int(m.group(4))
    if kind == "phy" and j >= 16: return m.group(0)
    return "void modp%s (float v) { }" % d
txt, n = re.subn(r"void modp(\d+) \(float v\) \{ (phy|wg|dk)Set \((\d+), (\d+), v\); \}", nop2, txt)
print("modp no-ops/kept:", n)
open(P, "w").write(txt)
print("ok")
