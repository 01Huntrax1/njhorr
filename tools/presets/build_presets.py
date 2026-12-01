#!/usr/bin/env python3
"""Writes the factory presets to presets/<Folder>/<Name>.njopreset (copy the folder content into Documents/Njohrr/Presets).
Parameters are named exactly like in the plugin (native_ui/NjoData.gen.cpp, e.g. "OSC 1 Swarm Order"); everything a preset does not name loads as the Init value.
Mod matrix: slot(n, source, dest name, amount), dest names as in the Dest list (patch/index.js MOD_DST).   Usage: build_presets.py [outdir]"""
import json, os, re, sys, time
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
OUT = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "presets")
def specs():
    g = open(os.path.join(ROOT, "native_ui", "NjoData.gen.cpp")).read(); d = {}
    for m in re.finditer(r'Spec \{ (\d+), NJ_S\("([^"]*)"\), (-?[\d.e+-]+), (-?[\d.e+-]+), (-?[\d.e+-]+), NJ_S\("([^"]*)"\), NJ_S\("([^"]*)"\)', g):
        d[m.group(2)] = (int(m.group(1)), float(m.group(3)), float(m.group(4)), float(m.group(5)))
    return d
SP = specs()
MD = json.loads(re.search(r"const MOD_DST = (\[.*?\]);\n", open(os.path.join(ROOT, "patch", "index.js")).read()).group(1))
SRC = {"LFO": 1, "Env": 11, "Vel": 21, "Key": 22, "Rand": 23}
def src(name): return SRC[name.rstrip("0123456789")] + (int(name.lstrip("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz") or 1) - 1 if name[-1].isdigit() else 0)
class P:
    def __init__(s, folder, name, wt=None): s.folder, s.name, s.p, s.wt, s.slots = folder, name, {}, wt, 0
    def set(s, n, v):
        assert n in SP, n
        i, lo, hi, _ = SP[n]; assert lo - 1e-6 <= v <= hi + 1e-6, (s.name, n, v, lo, hi); s.p[i] = v; return s
    def o(s, n, **kv):   # OSC n: keys are "Suffix with underscores"
        for k, v in kv.items(): s.set("OSC %d %s" % (n, k.replace("_", " ")), v)
        return s
    def g(s, **kv):
        for k, v in kv.items(): s.set(k.replace("_", " "), v)
        return s
    def fx(s, slot, typ, mode=0, mix=1.0, *pp):   # Main rack slot 1..10
        b = "Main FX %d " % slot; s.set(b + "Type", typ).set(b + "On", 1).set(b + "Mix", mix).set(b + "Mode", mode)
        for k, v in enumerate(pp): s.set(b + "P%d" % (k + 1), v)
        return s
    def mod(s, source, dest, amount):
        s.slots += 1; assert s.slots <= 20 and dest in MD, (s.name, dest)
        s.set("Slot %d Source" % s.slots, source).set("Slot %d Dest" % s.slots, MD.index(dest)).set("Slot %d Amount" % s.slots, amount); return s
    def env(s, a, d, su, r): return s.g(Attack=a, Decay=d, Sustain=su, Release=r)
    def flt(s, n, typ, cut, res, eg=0.0, key=0.5): return s.o(n, Filter_On=1, Filter_Type=typ, Filter_Cutoff=cut, Filter_Resonance=res, Filter_EG_Int=eg, Filter_Key_Track=key)
    def save(s):
        d = os.path.join(OUT, s.folder); os.makedirs(d, exist_ok=True)
        refs = {}
        if s.wt: refs["wt0"] = {"name": s.wt, "size": os.path.getsize(os.path.join(ROOT, "wavetables", "Factory", s.wt)), "folder": "Factory"}
        rec = {"format": "njohrr-preset", "version": 1, "name": s.name, "saved": 1790000000000, "params": {str(k): v for k, v in sorted(s.p.items())}, "refs": refs}
        open(os.path.join(d, s.name + ".njopreset"), "w").write(json.dumps(rec))
ALL = []
def new(*a, **k): p = P(*a, **k); ALL.append(p); return p
# ---- Basses
new("Basses", "Swarm Sub").o(1, Source=14, Octave=-1, Swarm_Partials=6, Swarm_Order=1.0, Swarm_Repel=0.1, Swarm_Wander=0.0, Swarm_Spread=0.2, Swarm_Tilt=-0.4, Swarm_Width=0.1).flt(1, 0, 1400, 0.15).env(2, 300, 0.85, 120).g(Glide=40, Synth_Drive=0.15)
new("Basses", "Swarm Growl").o(1, Source=14, Octave=-1, Swarm_Partials=12, Swarm_Order=0.35, Swarm_Repel=0.5, Swarm_Wander=0.4, Swarm_Speed=0.6, Swarm_Spread=0.8, Swarm_Tilt=0.1, Swarm_Width=0.3) \
    .flt(1, 0, 2600, 0.35, 0.3).o(1, Filter_EG_Decay=350, Filter_EG_Sustain=0.2).env(2, 400, 0.7, 150).mod(1, "OSC 1 Swarm Order", 0.35).g(LFO_1_Rate=0.4)
new("Basses", "Kick 808").o(1, Source=5, Kick_Decay=900, Kick_Pitch_Sweep=3.0, Kick_Sweep_Time=80, Kick_Sub_Level=0.5, Kick_Click_Level=0.25, Kick_Drive=0.3).env(1, 1500, 1.0, 200)
new("Basses", "Reed Bass", ).o(1, Source=6, Octave=-1, Waveguide_Model=2, Waveguide_Decay=0.7, Waveguide_Tone=0.5, Waveguide_Excite=0.7, Waveguide_Noise=0.1).env(2, 600, 0.8, 200)
# ---- Leads
new("Leads", "Swarm Lead").o(1, Source=14, Swarm_Partials=16, Swarm_Order=0.85, Swarm_Repel=0.2, Swarm_Wander=0.15, Swarm_Speed=0.5, Swarm_Spread=0.5, Swarm_Tilt=0.5, Swarm_Shimmer=0.3, Swarm_Width=0.8, Unison_Voices=3, Unison_Detune=0.15) \
    .flt(1, 0, 8000, 0.2).env(3, 250, 0.7, 250).g(Legato=1, Glide=60).fx(1, 4, 0, 0.35, 0.3, 0.5, 0, 0.6).fx(2, 3, 0, 0.3, 0.45, 0.35, 0.7, 1.0, 0.2)
new("Leads", "Highland Piper").o(1, Source=13, Level=0.7, Bagpipe_Scale=2, Bagpipe_Drone_Chord=1, Bagpipe_Drone_Level=0.5, Bagpipe_Vibrato=0.2).env(15, 400, 0.9, 120).g(Legato=1).fx(1, 8, 0, 0.25, 0.5, 0.5, 0.3, 1.0)
new("Leads", "JP Super Lead").o(1, Source=7, JP_Waveform=6, JP_Super_Saw_Detune=0.45, JP_Super_Saw_Mix=0.8, JP_Stereo_Width=0.8).flt(1, 0, 6500, 0.25, 0.3).env(3, 300, 0.75, 200).g(Legato=1, Glide=50).fx(1, 3, 0, 0.3, 0.4, 0.3, 0.7, 1.0, 0.1)
# ---- Pads
new("Pads", "Swarm Pad").o(1, Source=14, Swarm_Order=0.3, Swarm_Repel=0.4, Swarm_Wander=0.5, Swarm_Speed=0.15, Swarm_Spread=0.7, Swarm_Tilt=0.1, Swarm_Shimmer=0.5, Swarm_Width=1.0, Level=0.7) \
    .flt(1, 0, 5000, 0.15).env(900, 1000, 0.85, 1600).fx(1, 8, 0, 0.4, 0.7, 0.5, 0.3, 1.0).fx(2, 4, 3, 0.3, 0.2, 0.4, 0, 0.8)
new("Pads", "Frozen Swarm").o(1, Source=14, Swarm_Order=0.05, Swarm_Repel=0.3, Swarm_Wander=0.3, Swarm_Speed=0.05, Swarm_Spread=1.0, Swarm_Tilt=0.3, Swarm_Width=1.0, Level=0.6) \
    .env(1500, 1000, 0.9, 2500).fx(1, 41, 0, 1.0, 0.5, 0.2, 0.0, 0.5, 0.6, 0.5).mod(1, "Main FX 1 P1", 0.5).g(LFO_1_Rate=0.1).fx(2, 8, 3, 0.45, 0.8, 0.5, 0.3, 1.0)
new("Pads", "Glass Additive").o(1, Source=9, Additive_Partials=40, Additive_Tilt=0.1, Additive_Shimmer=0.4, Additive_Stereo_Spread=0.7, Additive_Formant_Gain=0.3).env(700, 800, 0.8, 1400).fx(1, 8, 0, 0.35, 0.6, 0.5, 0.2, 1.0)
# ---- Plucks / Keys
new("Plucks", "Karplus Pluck").o(1, Source=6, Waveguide_Model=0, Waveguide_Decay=0.55, Waveguide_Tone=0.6, Waveguide_Excite=0.7).env(1, 1200, 0.0, 400).fx(1, 3, 0, 0.25, 0.4, 0.4, 0.8, 1.0, 0.1)
new("Plucks", "Lute").o(1, Source=6, Waveguide_Model=5, Waveguide_Decay=0.5, Waveguide_Tone=0.55).env(1, 1400, 0.0, 400).fx(1, 8, 1, 0.2, 0.4, 0.5, 0.2, 1.0)
new("Plucks", "Handbell").o(1, Source=6, Waveguide_Model=15, Waveguide_Decay=0.7, Waveguide_Tone=0.65).env(1, 2500, 0.0, 800).fx(1, 8, 0, 0.35, 0.7, 0.5, 0.3, 1.0)
new("Plucks", "Modal Tom").o(1, Source=10, Drum_Decay=0.55, Drum_Tension=0.35, Drum_Size=0.6).env(1, 1200, 0.0, 300)
# ---- Textures
new("Textures", "Filter Table Sweep", wt="Resonant Saw.wav").o(1, Filter_On=0).env(10, 800, 0.9, 500).fx(1, 41, 0, 1.0, 0.3, 0.3, 0.0, 0.5, 0.5, 0.5).mod(1, "Main FX 1 P1", 0.8).g(LFO_1_Rate=0.25)
new("Textures", "Key Synced Table", wt="Saw to Square.wav").o(1, Filter_On=0).env(5, 600, 0.9, 400).fx(1, 41, 2, 1.0, 0.5, 0.5, 0.4, 0.5, 0.5, 0.5).mod(11, "Main FX 1 P3", 0.4)
new("Textures", "Spectral Whisper").o(1, Source=14, Swarm_Order=0.2, Swarm_Wander=0.4, Swarm_Speed=0.2, Swarm_Spread=0.9, Swarm_Width=1.0, Level=0.7).env(1200, 1000, 0.9, 2000).fx(1, 40, 4, 0.8, 0.6, 0.5, 0.0, 0.0, 0.3).fx(2, 8, 0, 0.45, 0.8, 0.5, 0.4, 1.0)
new("Textures", "Bagpipe Cathedral").o(1, Source=13, Level=0.6, Bagpipe_Scale=1, Bagpipe_Drone_Chord=2, Bagpipe_Drone_Level=0.8, Bagpipe_Colour_Mix=0.5).env(800, 800, 0.9, 1800).fx(1, 8, 3, 0.5, 0.8, 0.5, 0.3, 1.0)
def header(path):
    """native_ui/NjoFactoryPresets.h: the same files as C++ strings, written into Documents/Njohrr/Presets/Factory/<Folder>/ on the first start (NjoFactory.cpp)."""
    out = ["// generated by tools/presets/build_presets.py: the factory presets (JSON of .njopreset files)", "#pragma once", "namespace njo", "{",
           "    struct FactoryPreset { const char* folder; const char* name; const char* json; };", "    inline const FactoryPreset kFactoryPresets[] = {"]
    for p in ALL:
        f = os.path.join(OUT, p.folder, p.name + ".njopreset"); assert ")NJO\"" not in open(f).read()
        out.append('        { "%s", "%s", R"NJO(%s)NJO" },' % (p.folder, p.name, open(f).read()))
    out += ["    };", "}"]
    open(path, "w").write("\n".join(out) + "\n")
if __name__ == "__main__":
    for p in ALL: p.save()
    if len(sys.argv) <= 1: header(os.path.join(ROOT, "native_ui", "NjoFactoryPresets.h"))
    print(len(ALL), "presets ->", os.path.abspath(OUT))
