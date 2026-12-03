#!/usr/bin/env python3
"""Wave Terrain: 24 more terrains (12 -> 36).  Idempotent: patch/Eisenpuls_Synth.cmajor, patch/index.js, tools/osc/layout.py, native_ui/NjoTer.h.
Every new terrain is a short block of statements (the same text for Cmajor and C++, x y u v s tp are given, the result goes into z)."""
import os, re, sys
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
NEW = [  # name, body
 ("Bessel",       "float r = sqrt ((x - 0.35f) * (x - 0.35f) + (y + 0.2f) * (y + 0.2f)); z = sin (tp * 4.0f * s * r) * exp (-1.0f * r) * 1.5f;"),
 ("Sawtooth",     "float q = (u + v) * 0.5f + 0.5f; z = (q - floor (q)) * 2.0f - 1.0f;"),
 ("Triangle Grid","float q1 = u * 0.5f + 0.25f; float q2 = v * 0.5f + 0.25f; z = (abs (2.0f * (q1 - floor (q1)) - 1.0f) + abs (2.0f * (q2 - floor (q2)) - 1.0f)) * 1.0f - 1.0f;"),
 ("Hyperbola",    "z = sin (tp * 1.5f * u * v);"),
 ("Rose",         "float r = sqrt (x * x + y * y); z = cos (5.0f * atan2 (y, x)) * (1.0f - 0.5f * r) * sin (tp * 0.5f * s * r + 1.5708f);"),
 ("Galaxy",       "float r = sqrt (x * x + y * y); z = sin (2.0f * atan2 (y, x) - tp * 1.5f * s * r) * (1.0f - 0.4f * r);"),
 ("Moire",        "float d1 = sqrt ((x - 0.3f) * (x - 0.3f) + y * y); float d2 = sqrt ((x + 0.3f) * (x + 0.3f) + y * y); z = sin (tp * 4.0f * s * d1) * sin (tp * 4.0f * s * d2);"),
 ("Plasma",       "z = (sin (tp * u) + sin (tp * v) + sin (tp * (u + v)) + sin (tp * sqrt (u * u + v * v))) * 0.25f;"),
 ("Crosshatch",   "z = tanh (2.5f * (sin (tp * u) + sin (tp * v)));"),
 ("Ridges",       "z = 1.0f - 2.0f * abs (sin (tp * 0.75f * u + 1.5f * sin (tp * 0.5f * v)));"),
 ("Pinch",        "z = sin (tp * 1.5f * u / (0.5f + abs (v)));"),
 ("Terraces",     "float q = sin (tp * u) * 0.5f + sin (tp * v) * 0.5f; z = floor (q * 3.0f + 0.5f) / 3.0f;"),
 ("Chirp Lens",   "z = sin (tp * ((u - 0.3f) * (u - 0.3f) + (v + 0.2f) * (v + 0.2f)) * 3.0f);"),
 ("Beats",        "z = 0.5f * (sin (tp * 4.0f * u + sin (tp * v)) + sin (tp * 4.3f * u));"),
 ("Fold Field",   "z = sin (tp * (u + 0.5f * sin (tp * v))) * sin (tp * (v + 0.5f * sin (tp * u)));"),
 ("Squares",      "z = clamp (8.0f * sin (tp * 0.5f * u) * sin (tp * 0.5f * v), -1.0f, 1.0f);"),
 ("Lattice Fold", "z = sin (tp * (abs (u) + abs (v))) * cos (tp * (abs (u) - abs (v)));"),
 ("Chaos",        "z = sin (5.0f * sin (tp * u + 1.0f) + 5.0f * sin (tp * v + 2.0f));"),
 ("Harmonic Sum", "z = (sin (tp * u) + 0.5f * sin (2.0f * tp * u) + 0.33f * sin (3.0f * tp * u)) * cos (tp * 0.5f * v) * 0.7f;"),
 ("Vortex",       "float r = sqrt (x * x + y * y); z = sin (4.0f * (atan2 (y, x) + 2.0f * s * r));"),
 ("Square Rings", "float q = max (abs (u), abs (v)); z = sin (tp * 1.5f * q);"),
 ("Wave Packet",         "z = 2.0f * exp (-3.0f * (u * u + v * v)) * sin (tp * 3.0f * u + tp * 2.0f * v);"),
 ("Zigzag",       "float q1 = v * 1.0f + 0.25f; float q2 = u * 0.5f + 0.5f * (abs (2.0f * (q1 - floor (q1)) - 1.0f)) + 0.25f; z = abs (2.0f * (q2 - floor (q2)) - 1.0f) * 2.0f - 1.0f;"),
 ("Rosette",      "z = (sin (tp * 2.0f * u) * cos (tp * 3.0f * v) + 0.5f * sin (tp * 5.0f * (u + v))) * 0.66f;"),
]
OLD_NAMES = ["Sine Product", "Ripples", "Saddle", "Chebyshev", "Checker", "Spiral", "Diamond", "Interference", "Lattice", "Bumps", "Fractal", "Twist"]
NAMES = OLD_NAMES + [n for n, _ in NEW]; TOP = len(NAMES) - 1
def rd(p): return open(os.path.join(ROOT, p)).read()
def wr(p, s): open(os.path.join(ROOT, p), "w").write(s)

# ---- Cmajor
p = "patch/Eisenpuls_Synth.cmajor"; s = rd(p)
if "// TER2-BEGIN" not in s:
    old = "        else\n            z = float (sin (tp * u + 3.0f * sin (tp * v)));\n\n        return clamp (z, -1.0f, 1.0f);"
    assert s.count(old) == 1
    chain = "        else if (t == 11)\n            z = float (sin (tp * u + 3.0f * sin (tp * v)));\n        // TER2-BEGIN\n"
    for i, (n, body) in enumerate(NEW):
        kw = "else" if i == len(NEW) - 1 else "else if (t == %d)" % (12 + i)
        chain += "        %s\n        {   // %s\n            %s\n        }\n" % (kw, n, body)
    chain += "        // TER2-END\n\n        return clamp (z, -1.0f, 1.0f);"
    s = s.replace(old, chain)
    for a in ("clamp (int (terq (o, 10) + 0.5f), 0, 11)", "clamp (int (op.at (ob + 24) + 0.5f), 0, 11)"):
        assert a in s; s = s.replace(a, a.replace("0, 11)", "0, %d)" % TOP))
    s, n = re.subn(r'(name: "OSC \d Terrain (?:A|B)", min: 0\.0, max: )11\.0', lambda m: m.group(1) + "%d.0" % TOP, s); assert n == 12, n
    wr(p, s)
# ---- index.js
p = "patch/index.js"; s = rd(p)
if "Rosette" not in s:
    old = '"Fractal", "Twist"];'; assert s.count(old) == 1
    s = s.replace(old, '"Fractal", "Twist", ' + ", ".join('"%s"' % n for n, _ in NEW) + "];")
    s, n = re.subn(r'(\[\d+, "OSC \d Terrain (?:A|B)", 0, )11(, )', lambda m: m.group(1) + str(TOP) + m.group(2), s); assert n == 12, n
    wr(p, s)
# ---- layout.py
p = "tools/osc/layout.py"; s = rd(p)
if "Rosette" not in s:
    old = '"Fractal", "Twist"]'; assert s.count(old) == 1
    s = s.replace(old, '"Fractal", "Twist", ' + ", ".join('"%s"' % n for n, _ in NEW) + "]")
    for a in ('"Terrain A",     "Terrain",   0, 11,', '"Terrain B",              "Terrain B",   0, 11,'):
        assert s.count(a) == 1; s = s.replace(a, a.replace("0, 11,", "0, %d," % TOP))
    wr(p, s)
# ---- NjoTer.h (C++ twin) and the generator's template
for p in ("native_ui/NjoTer.h", "tools/osc/build_ter.py"):
    s = rd(p)
    if "TER2" in s: continue
    old = "            default: z = std::sin (tp * u + 3.0 * std::sin (tp * v)); break;\n"
    assert s.count(old) == 1, p
    cases = "            case 11: z = std::sin (tp * u + 3.0 * std::sin (tp * v)); break;\n            // TER2: terrains 12.. (tools/osc/build_ter2.py)\n"
    for i, (n, body) in enumerate(NEW):
        cases += "            %s { using std::sin; using std::cos; using std::exp; using std::tanh; using std::abs; using std::sqrt; using std::atan2; using std::floor; using std::max; %s break; }\n" % ("default:" if i == len(NEW) - 1 else "case %d:" % (12 + i), body.replace("clamp (", "cl2 ("))
    s = s.replace(old, cases)
    s = s.replace("        auto cl = [] (double a)", "        auto cl2 = [] (double a, double lo, double hi) { return a < lo ? lo : (a > hi ? hi : a); };\n        auto cl = [] (double a)", 1)
    open(os.path.join(ROOT, p), "w").write(s)
print("ok", TOP + 1, "terrains")
