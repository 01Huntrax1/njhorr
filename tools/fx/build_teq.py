#!/usr/bin/env python3
"""Idempotent, marker FX-TEQ: FX type 42 "Table EQ": an equaliser with 24 bands whose SHAPES are filter tables.  Every band has its own table (24 banks 12..35 of the table memory: a wavetable
loaded as a curve or as a spectrum, built-in = flat +1 = a plain bell), its frame (Frame), its depth (Amount, +-Range dB), a fine tune of its centre (+-1 octave) and an On switch.  The bands sit
log spaced from Low to High; the table frame of a band is stretched over Width octaves around its centre under a raised cosine window (so a flat table is a bell); the bands add up in dB.
The result is applied by the FFT filter of the Filter Table effect (STFT 1024, zero phase, latency 1024 samples).  Band parameters 14000 + 4 * band + (On, Frame, Amount, Tune) are global (one Table EQ
set for the whole plugin); P1 Low, P2 High, P3 Width, P4 Range (dB), P5 Contrast (table values ^ 2^(3 (c - 0.5))), P6 Gain.   Run after build_ftx.py.   build_teq.py [patch dir]"""
import os, re, sys
root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
pdir = sys.argv[1] if len(sys.argv) > 1 else os.path.join(root, 'patch')
P = os.path.join(pdir, 'Eisenpuls_Synth.cmajor'); IP = os.path.join(pdir, 'index.js')
src = open(P).read(); idx = open(IP).read()
if 'FX-TEQ' in src:
    print('already applied'); sys.exit(0)
def rep(old, new, s='src'):
    global src, idx
    t = src if s == 'src' else idx
    assert t.count(old) == 1, (old[:70], t.count(old))
    t = t.replace(old, new)
    if s == 'src': src = t
    else: idx = t
NT = 42
src, n = re.subn(r'(FX \d+ Type",\s*min: 0\.0, max: )41\.0', r'\g<1>%d.0' % NT, src); assert n > 100, n
src, n = re.subn(r'(Euro M\d+ FX Type", min: 0\.0, max: )41\.0', r'\g<1>%d.0' % NT, src); assert n == 20, n
rep('int nt = clamp (t, 0, 41);', 'int nt = clamp (t, 0, %d);' % NT)
rep('        else if (ty == 41) y = fxFtab  (s, x);   // FX-FTAB\n', '        else if (ty == 41) y = fxFtab  (s, x);   // FX-FTAB\n        else if (ty == 42) y = fxTeq   (s, x);   // FX-TEQ\n')
rep('        else if (ty == 41)\n        {\n            // FX-FTAB:', '''        else if (ty == 42)
        {
            // FX-TEQ: log2 low, log2 high, width (octaves), range (dB), contrast exponent, output gain
            fxD.at (db)     = float (log (fxExpMap (p1, 20.0f, 2000.0f))) * 1.442695f;
            fxD.at (db + 1) = float (log (fxExpMap (p2, 2000.0f, 20000.0f))) * 1.442695f;
            fxD.at (db + 2) = 0.5f + 3.5f * p3;
            fxD.at (db + 3) = 3.0f + 21.0f * p4;
            fxD.at (db + 4) = float (pow (2.0f, (p5 - 0.5f) * 3.0f));
            fxD.at (db + 5) = float (pow (10.0f, (clamp (fxP.at (pb + 5), 0.0f, 1.0f) * 2.0f - 1.0f) * 0.6f));
        }
        else if (ty == 41)
        {
            // FX-FTAB:''')
rep('    int          ftxInit;\n', '    int          ftxInit;\n    float[96]    teqP;    // FX-TEQ: band parameters, 4 per band: On, Frame, Amount, Tune (14000 + 4 * band + k)\n')
# 36 banks: 0..5 filter, 6..11 shaper, 12..35 Table EQ bands
rep('float[393216] tblBuf;', 'float[1179648] tblBuf;')
rep('    int[16]       tblFr;', '    int[64]       tblFr;')
rep('        int b = clamp (c.bank, 0, 11);\n', '        int b = clamp (c.bank, 0, 35);\n')
rep('        int base = b * 32768;\n        tblFr.at (b) = 16;\n', '''        int base = b * 32768;

        if (b >= 12)   // FX-TEQ: a flat table (+1 everywhere) = a plain bell band
        {
            tblFr.at (b) = 1;

            for (int i = 0; i < 512; ++i)
                tblBuf.at (base + i) = 1.0f;

            return;
        }

        tblFr.at (b) = 16;
''')
rep('        for (int tb = 0; tb < 12; ++tb)\n            tblDefault (tb);\n', '        for (int tb = 0; tb < 36; ++tb)\n            tblDefault (tb);\n')
# parameters
decl = ''; ev = ''; ini = ''; rows = ''
NM = ['On', 'Frame', 'Amount', 'Tune']
for b in range(24):
    for j in range(4):
        lo, hi, d = [(0, 1, 1), (0, 1, 0), (-1, 1, 0), (-1, 1, 0)][j]
        pid = 14000 + 4 * b + j
        decl += '    input event float param%d [[ name: "Table EQ Band %d %s", min: %s, max: %s, init: %s, automatable: false ]];   // FX-TEQ\n' % (pid, b + 1, NM[j], float(lo), float(hi), float(d))
        ev += '    event param%d (float v) { teqP.at (%d) = v; }   // FX-TEQ\n' % (pid, 4 * b + j)
        if j == 0: ini += '        teqP.at (%d) = 1.0f;   // FX-TEQ\n' % (4 * b)
        rows += '        L.push([%d, "Table EQ Band %d %s", %s, %s, %s, "", "%s", %s, 1, "%s"]);\n' % (pid, b + 1, NM[j], lo, hi, d, 'btn' if j == 0 else 'knb', '["Off", "On"]' if j == 0 else 'null', NM[j])
a = '    input event float param3929 '
i = src.index(a); j = src.index('\n', i) + 1
src = src[:j] + decl + src[j:]
rep('    event param3920 (float v) { arpOn = v; }', ev + '    event param3920 (float v) { arpOn = v; }')
rep('        // MOD-SQM defaults\n', '        // MOD-SQM defaults\n' + ini)
CODE = '''    // ================= FX-TEQ: Table EQ (FX type 42), 24 bands with a filter table each =================
    // the gain curve of all bins in dB, then to gains; the bands add up, the frame of a band is stretched over Width octaves around its centre
    void fxTeqGains (int s)
    {
        int   db    = s * 16;
        float lo    = fxD.at (db);
        float hi    = fxD.at (db + 1);
        float wid   = fxD.at (db + 2);
        float rng   = fxD.at (db + 3);
        float ex    = fxD.at (db + 4);
        float og    = fxD.at (db + 5);
        float binHz = float (processor.frequency) / 1024.0f;

        for (int k = 0; k < 513; ++k)
            ftxG.at (k) = 0.0f;

        for (int b = 0; b < 24; ++b)
        {
            float amt = teqP.at (b * 4 + 2) * rng;

            if (teqP.at (b * 4) > 0.5f && amt != 0.0f)
            {
                float fc  = lo + (hi - lo) * float (b) / 23.0f + teqP.at (b * 4 + 3);
                float pos = teqP.at (b * 4 + 1);
                int   k0  = max (0, int (float (pow (2.0f, fc - wid * 0.5f)) / binHz));
                int   k1  = min (512, int (float (pow (2.0f, fc + wid * 0.5f)) / binHz) + 1);

                for (int k = k0; k < k1 + 1; ++k)
                {
                    float u = (float (log (max (float (k), 1.0f) * binHz)) * 1.442695f - fc) / wid + 0.5f;

                    if (u > 0.0f && u < 1.0f)
                    {
                        float w = 0.5f - 0.5f * float (cos (6.2831853f * u));
                        float v = tblRead (12 + b, pos, u);

                        if (ex > 1.001f || ex < 0.999f)
                            v = v < 0.0f ? -float (pow (-v, ex)) : float (pow (v, ex));

                        ftxG.at (k) += v * amt * w;
                    }
                }
            }
        }

        for (int k = 0; k < 513; ++k)
            ftxG.at (k) = float (pow (10.0f, clamp (ftxG.at (k), -36.0f, 36.0f) / 20.0f)) * og;
    }

    void fxTeqFrame (int s, int wp)
    {
        int vb = s * 4096;

        for (int n = 0; n < 1024; ++n)
        {
            int   ix = (wp + n) & 1023;
            float w  = ftxWin.at (n);
            ftxZr.at (n) = ftxV.at (vb + ix) * w;
            ftxZi.at (n) = ftxV.at (vb + 1024 + ix) * w;
        }

        fxFtFft (-1.0f);
        fxTeqGains (s);

        for (int k = 0; k < 1024; ++k)
        {
            float g = ftxG.at (k <= 512 ? k : 1024 - k);
            ftxZr.at (k) = ftxZr.at (k) * g;
            ftxZi.at (k) = ftxZi.at (k) * g;
        }

        fxFtFft (1.0f);

        for (int n = 0; n < 1024; ++n)
        {
            int   ix = (wp + n) & 1023;
            float w  = ftxWin.at (n) * 0.00065104167f;
            ftxV.at (vb + 2048 + ix) += ftxZr.at (n) * w;
            ftxV.at (vb + 3072 + ix) += ftxZi.at (n) * w;
        }
    }

    float<2> fxTeq (int s, float<2> x)
    {
        if (s >= 48)
            return x;

        if (ftxInit == 0)
            fxFtInit();

        int vb = s * 4096;
        int wp = ftxP.at (s);
        ftxV.at (vb + wp)        = x[0];
        ftxV.at (vb + 1024 + wp) = x[1];
        float<2> y = float<2> (ftxV.at (vb + 2048 + wp), ftxV.at (vb + 3072 + wp));
        ftxV.at (vb + 2048 + wp) = 0.0f;
        ftxV.at (vb + 3072 + wp) = 0.0f;
        wp = (wp + 1) & 1023;
        ftxP.at (s) = wp;

        if ((wp & 255) == 0)
            fxTeqFrame (s, wp);

        return y;
    }

'''
rep('    // One slot: dry/wet mix of the selected effect;', CODE + '    // One slot: dry/wet mix of the selected effect;')
m = re.search(r'const int\[168\] fxExTab = \(([^)]*)\);', src); assert m
tab = [int(v) for v in m.group(1).split(',')]; assert len(tab) == 168
tab += [3, 7, 8, 11]
src = src[:m.start()] + 'const int[172] fxExTab = (' + ', '.join(str(v) for v in tab) + ');' + src[m.end():]
hp = os.path.join(root, 'native_ui', 'NjoFxEx.h'); h = open(hp).read()
m = re.search(r'static const int tab\[168\] = \{ ([^}]*) \};', h); assert m
h = h[:m.start()] + 'static const int tab[172] = { ' + ', '.join(str(v) for v in tab) + ' };' + h[m.end():]
open(hp, 'w').write(h)
entry = '''    // FX-TEQ: Table EQ, 24 bands with one filter table each (band parameters 14000 + 4 * band)
    { n: "Table EQ", mix: 1, modes: [],
      p: [["Low", fxHz(20, 2000), 0.15], ["High", fxHz(2000, 20000), 0.903], ["Width", fxLin(0.5, 4, 1, "oct"), 0.2], ["Range", fxLin(3, 24, 0, "dB"), 0.43], ["Contrast", fxLin(-100, 100, 0, "%"), 0.5], ["Gain", fxDb(-12, 12), 0.5]] },
'''
mm = re.search(r'\n\];\n// the three racks', idx); assert mm
idx = idx[:mm.start() + 1] + entry + idx[mm.start() + 1:]
anchor = '        L.push([5800, "Melodic Length",'
assert idx.count(anchor) == 1
idx = idx.replace(anchor, '        // FX-TEQ\n' + rows + anchor)
src += '\n// FX-TEQ\n'
open(P, 'w').write(src); open(IP, 'w').write(idx); print('FX-TEQ applied')
