#!/usr/bin/env python3
"""Idempotent, marker FX-FTAB2: the Filter Table effect (FX 41) gets its OWN table per effect slot, independent of the oscillators: banks 36 + slot (slot 0..47 = the global effect slots) of the table memory
(tblBuf 84 banks, built-in default = the 16 filter frames).  The Table knob (P4) becomes Tilt (+-6 dB per octave around the cutoff); the parameter ids stay.   Run after build_teq.py.   build_ftx2.py [patch dir]"""
import os, re, sys
root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
pdir = sys.argv[1] if len(sys.argv) > 1 else os.path.join(root, 'patch')
P = os.path.join(pdir, 'Eisenpuls_Synth.cmajor'); IP = os.path.join(pdir, 'index.js')
src = open(P).read(); idx = open(IP).read()
if 'FX-FTAB2' in src:
    print('already applied'); sys.exit(0)
def rep(old, new, s='src'):
    global src, idx
    t = src if s == 'src' else idx
    assert t.count(old) == 1, (old[:70], t.count(old))
    t = t.replace(old, new)
    if s == 'src': src = t
    else: idx = t
rep('float[1179648] tblBuf;', 'float[2752512] tblBuf;')
rep('    int[64]       tblFr;', '    int[128]      tblFr;')
rep('        int b = clamp (c.bank, 0, 35);\n', '        int b = clamp (c.bank, 0, 83);\n')
rep('        if (b >= 12)   // FX-TEQ: a flat table', '        if (b >= 12 && b < 36)   // FX-TEQ: a flat table')
rep('                if (b < 6)\n                {\n                    float o = (u - 0.5f) * 8.0f;', '                if (b < 6 || b >= 36)   // 0..5 filter tables of the oscillators, 36.. filter tables of the Filter Table effect slots\n                {\n                    float o = (u - 0.5f) * 8.0f;')
rep('        for (int tb = 0; tb < 36; ++tb)\n            tblDefault (tb);\n', '        for (int tb = 0; tb < 84; ++tb)\n            tblDefault (tb);\n')
# derive: bank = 36 + slot, P4 = tilt
rep('            fxD.at (db + 3) = float (clamp (int (p4 * 5.0f + 0.5f), 0, 5));\n            fxD.at (db + 4) = 2.0f + 12.0f * p5;\n            fxD.at (db + 5) = float (pow (10.0f, (clamp (fxP.at (pb + 5), 0.0f, 1.0f) * 2.0f - 1.0f) * 0.6f));\n        }\n        else if (ty == 40)',
    '            fxD.at (db + 3) = (p4 * 2.0f - 1.0f);   // FX-FTAB2: tilt, the table is the own bank of the slot\n            fxD.at (db + 4) = 2.0f + 12.0f * p5;\n            fxD.at (db + 5) = float (pow (10.0f, (clamp (fxP.at (pb + 5), 0.0f, 1.0f) * 2.0f - 1.0f) * 0.6f));\n        }\n        else if (ty == 40)')
rep('        int   bank  = int (fxD.at (db + 3) + 0.5f);\n        float width = fxD.at (db + 4);\n        float og    = fxD.at (db + 5);\n        int   law   = clamp (fxMode.at (s), 0, 1);',
    '        int   bank  = 36 + s;   // FX-FTAB2: the table of the slot\n        float tilt  = fxD.at (db + 3);\n        float width = fxD.at (db + 4);\n        float og    = fxD.at (db + 5);\n        int   law   = clamp (fxMode.at (s), 0, 1);')
rep('            if (ex > 1.001f)\n                g = float (pow (g, ex));\n\n            ftxG.at (k) = g * og;',
    '            if (ex > 1.001f)\n                g = float (pow (g, ex));\n\n            if (tilt != 0.0f)\n                g = g * float (pow (2.0f, tilt * (float (log (f)) * 1.442695f - lfc)));\n\n            ftxG.at (k) = g * og;')
rep('["Frame", fxPct, 0], ["Table", fxLin(1, 6, 0, ""), 0], ["Range", fxLin(2, 14, 1, "oct"), 0.583], ["Gain", fxDb(-12, 12), 0.5]] },', '["Frame", fxPct, 0], ["Tilt", fxLin(-6, 6, 1, "dB/oct"), 0.5], ["Range", fxLin(2, 14, 1, "oct"), 0.583], ["Gain", fxDb(-12, 12), 0.5]] },', 'idx')
src += '\n// FX-FTAB2\n'
open(P, 'w').write(src); open(IP, 'w').write(idx); print('FX-FTAB2 applied')
