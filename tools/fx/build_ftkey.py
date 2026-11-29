#!/usr/bin/env python3
"""Idempotent, marker FX-FTKEY: key sync for the Filter Table effect (FX 41).  Modes 2 / 3 (Linear Key / dB Key) scale the cutoff with the last played note (C4 = 261.63 Hz = the
Cutoff knob as it is), like the key modes of Waveguide / Yaybahar (FX-KEYTRACK).  Run after build_ftx2.py.   build_ftkey.py [patchdir]"""
import os, sys
root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
pdir = sys.argv[1] if len(sys.argv) > 1 else os.path.join(root, 'patch')
P = os.path.join(pdir, 'Eisenpuls_Synth.cmajor'); IP = os.path.join(pdir, 'index.js')
src = open(P).read(); idx = open(IP).read()
if 'FX-FTKEY' in src: print('already applied'); sys.exit(0)
def rep(old, new, which='src'):
    global src, idx
    t = src if which == 'src' else idx
    assert t.count(old) == 1, (old[:70], t.count(old))
    t = t.replace(old, new)
    if which == 'src': src = t
    else: idx = t
rep('            fxD.at (db)     = float (log (fxExpMap (p1, 20.0f, 20000.0f))) * 1.442695f;\n            fxD.at (db + 1) = float (pow (2.0f, p2 * 3.0f));',
    '            fxD.at (db)     = float (log (fxExpMap (p1, 20.0f, 20000.0f))) * 1.442695f;\n            if (s < 48 && fxMode.at (s) >= 2)   // FX-FTKEY: key sync, the cutoff follows the last note\n                fxD.at (db) += float (log (fxKeyHz() / 261.63f)) * 1.442695f;\n            fxD.at (db + 1) = float (pow (2.0f, p2 * 3.0f));')
rep('        int   law   = clamp (fxMode.at (s), 0, 1);\n        float binHz', '        int   law   = fxMode.at (s) & 1;   // FX-FTKEY: modes 2 / 3 = the same laws with key sync\n        float binHz')
rep('|| (kt >= 36 && kt <= 37 && fxMode.at (ks) >= 3))', '|| (kt >= 36 && kt <= 37 && fxMode.at (ks) >= 3) || (kt == 41 && fxMode.at (ks) >= 2))')
rep('{ n: "Filter Table", mix: 1, modes: ["Linear", "dB"],', '{ n: "Filter Table", mix: 1, modes: ["Linear", "dB", "Linear Key", "dB Key"],', 'idx')
src += '\n// FX-FTKEY\n'
open(P, 'w').write(src); open(IP, 'w').write(idx); print('FX-FTKEY applied')
