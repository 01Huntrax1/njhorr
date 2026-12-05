#!/usr/bin/env python3
"""Factory recorded samples: a curated selection of the CC0 / public domain stargate-sample-pack (https://github.com/stargatedaw/stargate-sample-pack:
Fugue State Audio, Karoryfer drums, freesound CC0 drums, Versilian VCSL / VSCO-2-CE percussion, microlag one shots, Stargate DAW synthesis) converted to
mono 16 bit 44.1 kHz WAV, trimmed (start silence, max length, short fade) and normalised, written as C++ arrays into native_ui/recdata/.  The plugin installs
them as Samples/Factory/Recorded/<Category>/<Name>.wav (native_ui/NjoFactory.cpp).
   git clone --depth 1 https://github.com/stargatedaw/stargate-sample-pack /tmp/sg
   python3 tools/samples/build_recdata.py /tmp/sg/stargate-sample-pack"""
import glob, os, re, shutil, struct, subprocess, sys
import numpy as np
root = sys.argv[1]
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "native_ui", "recdata")
SR = 44100

def pretty(stem):
    s = re.sub(r"^\d+__[^_]+__", "", stem)               # freesound: id__user__name
    s = re.sub(r"[_\-]+", " ", s)
    words = [w for w in s.split() if w.lower() not in ("rr1", "rr2", "mid", "sum", "hit1", "hitn", "vl1", "vl2")]
    words = [w.lower() if re.fullmatch(r"[Vv]\d", w) else (w if w.isupper() and len(w) <= 3 else w[:1].upper() + w[1:]) for w in words]
    out = ""
    for w in words:
        if len((out + " " + w).strip()) > 34: break
        out = (out + " " + w).strip()
    return out or s[:34]

# (category, glob relative to root, max seconds, max files or None, optional name prefix)
SEL = [
 ("Kicks",      "fugue-state-audio/drums/kicks/*.wav", 1.5, None, "FSA "),
 ("Kicks",      "karoryfer/kicks/*.wav", 1.5, None, "Acoustic "),
 ("Kicks",      "freesound/drums/kick/*.wav", 1.5, None, ""),
 ("Kicks",      "stargate/kicks/*.wav", 1.5, None, "Stargate "),
 ("Kicks",      "microlag/One-Shots/Drums/Kick*.wav", 1.5, None, "Microlag "),
 ("Snares",     "fugue-state-audio/drums/snares/*.wav", 1.2, None, "FSA "),
 ("Snares",     "karoryfer/snares/*.wav", 1.2, None, "Acoustic "),
 ("Snares",     "freesound/drums/snare/*.wav", 1.2, None, ""),
 ("Snares",     "microlag/One-Shots/Drums/Snare*.wav", 1.2, None, "Microlag "),
 ("Snares",     "sgossner/VCSL/Membranophones/Snare Drum, Modern 3/Snare4_HitSN_v[245]_rr1_Mid.wav", 1.2, None, "VCSL "),
 ("Snares",     "sgossner/VCSL/Membranophones/Snare Drum, Modern 3/Snare4_rimshot_v[24]_rr1_Mid.wav", 1.2, None, "VCSL "),
 ("Snares",     "sgossner/VCSL/Membranophones/Snare Drum, Modern 3/Snare4_Xstick_v2_rr1_Mid.wav", 1.2, None, "VCSL "),
 ("Claps",      "fugue-state-audio/drums/claps/*.wav", 1.0, None, "FSA "),
 ("Claps",      "freesound/drums/clap/*.wav", 1.0, None, ""),
 ("Claps",      "microlag/One-Shots/Drums/Clap*.wav", 1.0, None, "Microlag "),
 ("Hats",       "fugue-state-audio/drums/hihats/*.wav", 1.0, None, "FSA "),
 ("Hats",       "karoryfer/hihats/*.wav", 1.0, None, "Acoustic "),
 ("Hats",       "freesound/drums/cymbal/closed/*", 1.0, None, "Closed "),
 ("Hats",       "freesound/drums/cymbal/open/*", 1.0, None, "Open "),
 ("Hats",       "stargate/hats/*.wav", 1.0, None, "Stargate "),
 ("Hats",       "microlag/One-Shots/Drums/Hihat*.wav", 1.0, None, "Microlag "),
 ("Toms",       "fugue-state-audio/drums/toms/*.wav", 1.5, None, "FSA "),
 ("Toms",       "karoryfer/toms/*.wav", 1.5, None, "Acoustic "),
 ("Cymbals",    "fugue-state-audio/drums/cymbals/*.wav", 2.5, None, "FSA "),
 ("Cymbals",    "karoryfer/cymbals/*.wav", 2.5, None, "Acoustic "),
 ("Cymbals",    "freesound/drums/cymbal/crash/*.wav", 2.5, None, "Crash "),
 ("Percussion", "fugue-state-audio/drums/percussion/*.wav", 1.8, None, "FSA "),
 ("Percussion", "karoryfer/percussion/*.wav", 1.8, None, ""),
 ("Percussion", "freesound/drums/rimshot/*", 1.8, None, "Rimshot "),
 ("Percussion", "sgossner/VCSO-2-CE/Percussion/Anvil_Hit1_v1_Sum.wav", 1.8, None, ""),
 ("Percussion", "sgossner/VCSO-2-CE/Percussion/BellTree_Stroke1_v1_Sum.wav", 2.5, None, ""),
 ("Percussion", "sgossner/VCSO-2-CE/Percussion/Cowbell1_Hit_v1_rr1_Sum.wav", 1.8, None, ""),
 ("Percussion", "sgossner/VCSO-2-CE/Percussion/LogDrumHi_MedM_v1_rr2_Sum.wav", 1.8, None, ""),
 ("Percussion", "sgossner/VCSO-2-CE/Percussion/Triangle3-Hit_v1_rr1_Sum.wav", 3.0, None, ""),
 ("Percussion", "sgossner/VCSO-2-CE/Percussion/gongHit_f.wav", 3.5, None, ""),
 ("Percussion", "sgossner/VCSO-2-CE/Percussion/Ratchet1-Crank_v1_rr2_Sum.wav", 1.8, None, ""),
 ("Congas and Bongos", "sgossner/VCSL/Membranophones/Conga/*_v2_rr1_*.wav", 1.0, None, "VCSL "),
 ("Congas and Bongos", "sgossner/VCSL/Membranophones/Bongos/*Hit*_v2_rr1_Mid.wav", 1.0, None, "VCSL "),
 ("Congas and Bongos", "freesound/drums/bongo/*.wav", 1.0, None, ""),
 ("Darbuka", "sgossner/VCSL/Membranophones/Darbuka/*_vl2_rr1.wav", 1.0, None, "VCSL "),
 ("Found Sounds", "fugue-state-audio/found-sounds/*.wav", 2.5, None, "FSA "),
 ("Guitar FX",  "fugue-state-audio/guitar-fx/*.wav", 2.5, None, "FSA "),
 ("FX",         "sgossner/VCSO-2-CE/Percussion/zap*.wav", 2.0, None, ""),
 ("FX",         "sgossner/VCSO-2-CE/Percussion/alien1_ff.wav", 2.0, None, ""),
 ("FX",         "microlag/One-Shots/FX/*.wav", 2.0, None, "Microlag "),
]

def load(path):
    r = subprocess.run(["ffmpeg", "-v", "error", "-i", path, "-ac", "1", "-ar", str(SR), "-f", "f32le", "-"], capture_output=True)
    return np.frombuffer(r.stdout, dtype="<f4").copy()

def process(x, maxsec):
    pk = np.abs(x).max() if len(x) else 0
    if pk < 1e-4: return None
    thr = pk * 10 ** (-50 / 20); idx = np.nonzero(np.abs(x) > thr)[0]
    a = max(0, idx[0] - 32); x = x[a:a + int(maxsec * SR)]
    # trailing silence
    idx = np.nonzero(np.abs(x) > pk * 10 ** (-62 / 20))[0]
    if len(idx): x = x[:min(len(x), idx[-1] + SR // 50)]
    f = min(len(x) // 4, int(0.04 * SR)); x = x.copy()
    if f > 8: x[-f:] *= np.linspace(1, 0, f)
    x = x - x.mean() * 0
    x = x / max(1e-6, np.abs(x).max()) * 0.9
    return x

def wav(x):
    d = (np.clip(x, -1, 1) * 32767).astype("<i2").tobytes()
    return b"RIFF" + struct.pack("<I", 36 + len(d)) + b"WAVEfmt " + struct.pack("<IHHIIHH", 16, 1, 1, SR, SR * 2, 2, 16) + b"data" + struct.pack("<I", len(d)) + d

rows = []; seen = set(); skipped = 0
for cat, pat, mx, lim, pre in SEL:
    for p in sorted(glob.glob(os.path.join(root, pat))):
        x = load(p)
        y = process(x, mx) if len(x) else None
        if y is None or len(y) < 400: skipped += 1; continue
        name = (pre + pretty(os.path.splitext(os.path.basename(p))[0])).strip()
        name = re.sub(r'[\\/:*?"<>|]', "", name)[:60].strip()
        k = (cat, name.lower()); n = 2
        while k in seen: k = (cat, (name + " %d" % n).lower()); n += 1
        seen.add(k); name = name if n == 2 else name + " %d" % (n - 1)
        rows.append((cat, name, wav(y)))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import synth909
for name, x in synth909.render_all():   # our own 909-style sounds (appended last, so the list of an older install keeps its order)
    rows.append(("909 Style", name, wav(x.astype(np.float64))))
shutil.rmtree(OUT, ignore_errors=True); os.makedirs(OUT)
total = 0; per = 0; fn = 0; out = None; table = []
for i, (cat, name, data) in enumerate(rows):
    if out is None or per > 1_500_000:
        if out: out.write("}\n"); out.close()
        out = open(os.path.join(OUT, "NjoRecData_%02d.cpp" % fn), "w"); fn += 1; per = 0
        out.write("// generated by tools/samples/build_recdata.py: CC0 samples of the stargate-sample-pack (see README)\nnamespace njo::recdata\n{\n")
    out.write("    extern const unsigned char r%03d[];\n    const unsigned char r%03d[] = {" % (i, i))
    for j, b in enumerate(data):
        if j % 40 == 0: out.write("\n        ")
        out.write("%d," % b)
    out.write("\n    };\n"); per += len(data); total += len(data); table.append((cat, name, i, len(data)))
out.write("}\n"); out.close()
with open(os.path.join(OUT, "NjoRecTable.cpp"), "w") as o:
    o.write('// generated by tools/samples/build_recdata.py\n#include "../NjoRecData.h"\nnamespace njo::recdata\n{\n')
    for _, _, i, _ in table: o.write("    extern const unsigned char r%03d[];\n" % i)
    o.write("    const Rec kRecs[] = {\n")
    for cat, name, i, sz in table: o.write('        { "%s", "%s", r%03d, %d },\n' % (cat, name, i, sz))
    o.write("    };\n    const int kRecCount = %d;\n}\n" % len(table))
with open(os.path.join(OUT, "..", "NjoRecData.h"), "w") as o:
    o.write("// the factory recorded samples (native_ui/recdata/, tools/samples/build_recdata.py): CC0 one shots as 16 bit mono WAV files\n#pragma once\nnamespace njo::recdata\n{\n    struct Rec { const char* folder; const char* name; const unsigned char* data; unsigned size; };\n    extern const Rec kRecs[];\n    extern const int kRecCount;\n}\n")
print("%d samples, %.2f MB, %d skipped" % (len(table), total / 1e6, skipped))
from collections import Counter
print(Counter(c for c, *_ in table))
