#!/usr/bin/env python3
"""Second batch of generic modulation destinations (dest 5668 + k), for what build_modall.py did not cover: the slots 1..10 of the Main FX and Bus 1 / Bus 2 racks (Mix, P1..P6), the Swarm
source knobs and the Table EQ band knobs (Frame, Amount, Tune).  Same mechanism as MODALL (handler -> void modqK (float v), base value + modulation, every 32 samples), own arrays and update loop.
The ids are listed once in tools/modall/ids2.json.  Idempotent.  Usage: build_modall2.py [patch.cmajor]"""
import os, re, json, sys
HERE = os.path.dirname(os.path.abspath(__file__)); R = os.path.join(HERE, "..", "..")
PATCH = sys.argv[1] if len(sys.argv) > 1 else os.path.join(R, "patch", "Eisenpuls_Synth.cmajor")
IDS = os.path.join(HERE, "ids2.json"); FIRST = 5668; OLDTOP = 5667
s = open(PATCH).read()
if "// MODALL2-BEGIN" in s and os.path.exists(IDS):
    print("already patched"); sys.exit(0)
if os.path.exists(IDS):
    ids = json.load(open(IDS))
else:
    g = open(os.path.join(R, "native_ui", "NjoData.gen.cpp")).read()
    spec = {}
    for m in re.finditer(r'Spec \{ (\d+), NJ_S\("([^"]*)"\), (-?[\d.e+-]+), (-?[\d.e+-]+), (-?[\d.e+-]+), NJ_S\("([^"]*)"\), NJ_S\("([^"]*)"\)', g):
        spec[int(m.group(1))] = (m.group(2), float(m.group(3)), float(m.group(4)), m.group(7))
    done = {r[0] for r in json.load(open(os.path.join(HERE, "ids.json")))}
    ids = []
    for m in re.finditer(r'^( *)event param(\d+)\s+\(float v\) \{(.*)\}[ \t]*(?://.*)?$', s, re.M):
        i = int(m.group(2)); b = m.group(3).strip()
        if i not in spec or i in done or not b or "mm" in b or "return" in b: continue
        n, lo, hi, kind = spec[i]
        if (kind == "sld" and (re.match(r"(Main|Bus \d) FX \d+ (Mix|P\d)$", n) or re.match(r"OSC \d Swarm ", n))) or (kind == "knb" and re.match(r"Table EQ Band \d+ (Frame|Amount|Tune)$", n)):
            ids.append([i, n, lo, hi])
    ids.sort(); json.dump(ids, open(IDS, "w"))
N = len(ids); idx = {r[0]: k for k, r in enumerate(ids)}
funcs = []; cnt = 0
def rep(m):
    global cnt
    i = int(m.group(2))
    if i not in idx: return m.group(0)
    k = idx[i]; lo, hi = ids[k][2], ids[k][3]; body = m.group(3).strip(); cnt += 1
    funcs.append("    void modq%d (float v) { %s }" % (k, body))
    return "%sevent param%d (float v) { gen2Base.at (%d) = v; gen2Set.at (%d) = 1; modq%d (clamp (v + gen2Norm.at (%d) * %s, %s, %s)); }" % (
        m.group(1), i, k, k, k, k, repr(round((hi - lo) * 0.5, 6)) + "f", repr(lo) + "f", repr(hi) + "f")
s = re.sub(r'^( *)event param(\d+)\s+\(float v\) \{(.*)\}[ \t]*(?://.*)?$', rep, s, flags=re.M)
assert cnt == N, (cnt, N)
def tree(a, b, ind):
    p = " " * ind
    if b - a == 1:
        lo, hi = ids[a][2], ids[a][3]
        return "%smodq%d (clamp (b + n * %sf, %sf, %sf));\n" % (p, a, repr(round((hi - lo) * 0.5, 6)), repr(lo), repr(hi))
    mid = (a + b) // 2
    return "%sif (k < %d)\n%s{\n%s%s}\n%selse\n%s{\n%s%s}\n" % (p, mid, p, tree(a, mid, ind + 4), p, p, p, tree(mid, b, ind + 4), p)
BLOCK = '''    // MODALL2-BEGIN
    float[%(N)d] gen2Base;
    int[%(N)d]   gen2Set;
    float[%(N)d] gen2Norm;
    float[%(N)d] gen2Acc;
    int[%(N)d]   gen2Mark;
    int[%(N)d]   gen2In;
    int[512]     gen2List;
    int          gen2N;
    int          gen2Stamp;

%(funcs)s

    void gen2Apply (int k)
    {
        float b = gen2Base.at (k);
        float n = gen2Norm.at (k);

        if (gen2Set.at (k) == 0)
            return;

%(cases)s    }

    // like genUpdate for the destinations %(F)d .. %(L)d
    void gen2Update()
    {
        if (gen2N == 0 && mmTop == 0)
            return;

        gen2Stamp++;

        for (int i = 0; i < gen2N; ++i)
            gen2Acc.at (gen2List.at (i)) = 0.0f;

        int n = gen2N;

        for (int s = 0; s < mmTop; ++s)
        {
            int dd = mmDstI.at (s);
            int ss = mmSrcI.at (s);

            if (dd >= %(F)d && ss > 0)
            {
                int k = dd - %(F)d;

                if (k >= %(N)d)
                    continue;

                if (gen2Mark.at (k) != gen2Stamp)
                {
                    gen2Mark.at (k) = gen2Stamp;

                    if (gen2In.at (k) == 0)
                    {
                        gen2In.at (k) = 1;
                        gen2Acc.at (k) = 0.0f;
                        gen2List.at (n) = k;
                        ++n;
                    }
                }

                gen2Acc.at (k) += srcValueGlobal (ss) * mmAmt.at (s);
            }
        }

        int m = 0;

        for (int i = 0; i < n; ++i)
        {
            int   k = gen2List.at (i);
            float t = gen2Acc.at (k);

            if (abs (t - gen2Norm.at (k)) > 0.0005f)
            {
                gen2Norm.at (k) = t;
                gen2Apply (k);
            }

            if (gen2Mark.at (k) == gen2Stamp)
            {
                gen2List.at (m) = k;
                ++m;
            }
            else
            {
                gen2In.at (k)  = 0;
                gen2Acc.at (k) = 0.0f;
            }
        }

        gen2N = m;
    }
    // MODALL2-END

''' % dict(N=N, funcs="\n".join(funcs), cases=tree(0, N, 8), F=FIRST, L=FIRST + N - 1)
a = "    // MODX-DSP-BEGIN\n"; assert s.count(a) == 1
s = s.replace(a, BLOCK + a)
a = "            if ((++genTick & 31) == 0)\n                genUpdate();\n"; assert s.count(a) == 1
s = s.replace(a, "            if ((++genTick & 31) == 0)\n            {\n                genUpdate();\n                gen2Update();\n            }\n")
top = FIRST + N - 1
s = s.replace("clamp (int (v + 0.5f), 0, %d)" % OLDTOP, "clamp (int (v + 0.5f), 0, %d)" % top)
s = re.sub(r'(Dest \(0-)%d(, see Dest list\)", min: 0.0, max: )%d\.0' % (OLDTOP, OLDTOP), lambda m: "%s%d%s%d.0" % (m.group(1), top, m.group(2), top), s)
open(PATCH, "w").write(s); print("patched", N, "parameters, dest", FIRST, "..", top)
