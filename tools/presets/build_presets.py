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
# ---- Textures
new("Textures", "Filter Table Sweep", wt="Resonant Saw.wav").o(1, Filter_On=0).env(10, 800, 0.9, 500).fx(1, 41, 0, 1.0, 0.3, 0.3, 0.0, 0.5, 0.5, 0.5).mod(1, "Main FX 1 P1", 0.8).g(LFO_1_Rate=0.25)
new("Textures", "Key Synced Table", wt="Saw to Square.wav").o(1, Filter_On=0).env(5, 600, 0.9, 400).fx(1, 41, 2, 1.0, 0.5, 0.5, 0.4, 0.5, 0.5, 0.5).mod(11, "Main FX 1 P3", 0.4)
new("Textures", "Spectral Whisper").o(1, Source=14, Swarm_Order=0.2, Swarm_Wander=0.4, Swarm_Speed=0.2, Swarm_Spread=0.9, Swarm_Width=1.0, Level=0.7).env(1200, 1000, 0.9, 2000).fx(1, 40, 4, 0.8, 0.6, 0.5, 0.0, 0.0, 0.3).fx(2, 8, 0, 0.45, 0.8, 0.5, 0.4, 1.0)
new("Textures", "Bagpipe Cathedral").o(1, Source=13, Level=0.6, Bagpipe_Scale=1, Bagpipe_Drone_Chord=2, Bagpipe_Drone_Level=0.8, Bagpipe_Colour_Mix=0.5).env(800, 800, 0.9, 1800).fx(1, 8, 3, 0.5, 0.8, 0.5, 0.3, 1.0)
# ---- more presets (set 2): wavetable, terrain, alpha juno, kick, JP, additive, bagpipe, swarm
TABLE = {"Reese Bass": "Triangle to Saw.wav", "Sub Pulse": "PWM.wav", "Acid Squelch": "Resonant Saw.wav", "Classic Saw Lead": "Sine to Saw.wav", "Square Mono": "PWM.wav",
         "Soft Pluck": "Sine to Triangle.wav", "Digital Pluck": "FM Sine.wav", "Wobble Bass": "Hard Sync.wav", "Fold Bass": "Basic Shapes.wav", "Fold Lead": "Harmonics.wav",
         "Wide Wavetable Pad": "Vowels.wav", "Marimba Resonator": "Sine to Triangle.wav", "String Resonator": "Sine to Saw.wav", "Wavetable Morph": "Odd Harmonics.wav"}
def wt(n, folder, name, pos=0.0, w1=0, a1=0.5, w2=0, a2=0.5, **kv): return new(folder, name, wt=TABLE[name]).o(n, Source=0, WT_Position=pos, Warp_1_Mode=w1, Warp_1_Amount=a1, Warp_2_Mode=w2, Warp_2_Amount=a2, **kv)
# ---- Basses
wt(1, "Basses", "Reese Bass", 0.1, Unison_Voices=4, Unison_Detune=0.35, Unison_Style=0, Octave=-1).flt(1, 0, 900, 0.2, 0.2).env(3, 400, 0.85, 150).g(Glide=30, Synth_Drive=0.25).fx(1, 4, 0, 0.3, 0.3, 0.4, 0.5, 0.5)
wt(1, "Basses", "Sub Pulse", 0.0, 4, 0.5, Octave=-2).flt(1, 1, 500, 0.1).env(2, 250, 0.9, 120).g(Synth_Drive=0.1)
wt(1, "Basses", "Acid Squelch", 0.2, 0, 0.5, Octave=-1).flt(1, 18, 600, 0.75, 0.8).o(1, Filter_EG_Decay=220, Filter_EG_Sustain=0.0, Filter_Drive=0.4).env(2, 200, 0.5, 90).g(Glide=60, Legato=1)
new("Basses", "Juno Bass").o(1, Source=4, Juno_Saw_Level=0.6, Juno_Pulse_Level=0.5, Juno_Pulse_Width=0.4, Juno_Sub_Level=0.7, Octave=-1).flt(1, 1, 1200, 0.2, 0.3).o(1, Filter_EG_Decay=300, Filter_EG_Sustain=0.2).env(3, 350, 0.7, 140)
new("Basses", "Wobble Bass", wt=TABLE["Wobble Bass"]).o(1, Source=0, Octave=-1, Unison_Voices=2, Unison_Detune=0.2).flt(1, 24, 700, 0.5).env(3, 300, 0.9, 120).mod(1, "OSC 1 Cutoff", 0.55).g(LFO_1_Rate=2.0).fx(1, 1, 0, 0.3, 0.3)
new("Basses", "Kick Bass").o(1, Source=5, Kick_Mode=1, Kick_Decay=1200, Kick_Pitch_Sweep=1.5, Kick_Sub_Level=0.7, Kick_Click_Level=0.1, Kick_Tune=-5).env(1, 1200, 1.0, 200)
new("Basses", "Terrain Growl").o(1, Source=2, Terrain_A=12, Terrain_B=21, Terrain_Morph_A_to_B=0.4, Terrain_Scale=0.35, Terrain_Warp=0.5, Octave=-1).flt(1, 0, 1800, 0.3).env(3, 400, 0.8, 150).mod(1, "OSC 1 Position / Terrain Scale", 0.3).g(LFO_1_Rate=0.5)
new("Basses", "Swarm Reese").o(1, Source=14, Octave=-1, Swarm_Partials=8, Swarm_Order=0.6, Swarm_Wander=0.3, Swarm_Speed=0.3, Swarm_Spread=0.6, Swarm_Width=0.5).flt(1, 1, 1500, 0.2).env(3, 400, 0.8, 200).fx(1, 4, 0, 0.3, 0.3, 0.4, 0.5, 0.5)
new("Basses", "Fold Bass", wt=TABLE["Fold Bass"]).o(1, Source=0, Octave=-1, Warp_1_Mode=8, Warp_1_Amount=0.6).flt(1, 0, 2200, 0.15).env(3, 250, 0.8, 120).mod(11, "OSC 1 Warp 1 / Terrain Warp", 0.4)
# ---- Leads
wt(1, "Leads", "Classic Saw Lead", 0.15, Unison_Voices=5, Unison_Detune=0.3, Unison_Width=0.9).flt(1, 0, 7000, 0.2).env(3, 300, 0.8, 220).g(Legato=1, Glide=40).fx(1, 3, 0, 0.3, 0.4, 0.4, 0.6, 1.0, 0.2).fx(2, 8, 0, 0.2, 0.4, 0.5, 0.3, 1.0)
wt(1, "Leads", "Square Mono", 0.0, 4, 0.5, Unison_Voices=2, Unison_Detune=0.1).flt(1, 1, 5500, 0.25).env(4, 250, 0.85, 180).g(Legato=1, Glide=70).mod(1, "OSC 1 Pitch", 0.03).g(LFO_1_Rate=5.5, LFO_1_Delay=400)
new("Leads", "Juno Lead").o(1, Source=4, Juno_Saw_Level=0.8, Juno_Pulse_Level=0.3, Juno_Sub_Level=0.2, Juno_PWM_Depth=0.3, Juno_Vibrato=0.1).flt(1, 1, 6000, 0.2).env(5, 300, 0.8, 220).g(Legato=1, Glide=30).fx(1, 4, 0, 0.4, 0.3, 0.4, 0.5, 0.5)
new("Leads", "JP Hoover").o(1, Source=7, JP_Waveform=6, JP_Super_Saw_Detune=0.8, JP_Super_Saw_Mix=1.0, JP_Stereo_Width=1.0, JP_Drive=0.3).flt(1, 0, 4500, 0.35).env(3, 300, 0.8, 250).g(Glide=120, Legato=1).fx(1, 3, 0, 0.25, 0.4, 0.4, 0.6, 1.0, 0.2)
new("Leads", "JP Feedback Lead").o(1, Source=7, JP_Waveform=7, JP_Feedback=0.6, JP_Feedback_Color=0.4).flt(1, 0, 6500, 0.2).env(5, 300, 0.8, 250).g(Legato=1, Glide=50).fx(1, 8, 0, 0.2, 0.4, 0.5, 0.3, 1.0)
new("Leads", "Tri Mod Lead").o(1, Source=7, JP_Waveform=8, JP_Tri_Mod_Depth=0.6, JP_Tri_Mod_Ratio=0.3).flt(1, 1, 7000, 0.15).env(4, 300, 0.8, 200).g(Legato=1, Glide=40)
new("Leads", "Terrain Lead").o(1, Source=2, Terrain_A=7, Terrain_B=17, Terrain_Morph_A_to_B=0.3, Terrain_Scale=0.5, Terrain_Warp=0.2, Unison_Voices=2, Unison_Detune=0.15).flt(1, 0, 8000, 0.2).env(4, 300, 0.8, 250).g(Legato=1, Glide=40).mod(1, "OSC 1 Position / Terrain Scale", 0.2).g(LFO_1_Rate=0.7)
new("Leads", "Additive Whistle").o(1, Source=9, Additive_Spectrum_A=2, Additive_Spectrum_B=1, Additive_Morph=0.2, Additive_Partials=10, Additive_Tilt=-0.2, Additive_Shimmer=0.1).env(30, 300, 0.85, 250).g(Legato=1, Glide=60).mod(1, "OSC 1 Pitch", 0.02).g(LFO_1_Rate=5.0, LFO_1_Delay=500).fx(1, 8, 0, 0.25, 0.5, 0.5, 0.3, 1.0)
new("Leads", "Fold Lead", wt=TABLE["Fold Lead"]).o(1, Source=0, Warp_1_Mode=8, Warp_1_Amount=0.5, Warp_2_Mode=17, Warp_2_Amount=0.3).flt(1, 0, 9000, 0.15).env(3, 300, 0.8, 200).g(Legato=1, Glide=40).mod(11, "OSC 1 Warp 1 / Terrain Warp", 0.4)
# ---- Pads
new("Pads", "Warm Juno Pad").o(1, Source=4, Juno_Saw_Level=0.7, Juno_Pulse_Level=0.4, Juno_PWM_Depth=0.5, Juno_PWM_Rate=0.6, Juno_Sub_Level=0.2).flt(1, 1, 2800, 0.15).env(700, 900, 0.85, 1300).fx(1, 4, 0, 0.5, 0.25, 0.4, 0.5, 0.5).fx(2, 8, 0, 0.35, 0.7, 0.5, 0.3, 1.0)
new("Pads", "Super Saw Pad").o(1, Source=7, JP_Waveform=6, JP_Super_Saw_Detune=0.5, JP_Super_Saw_Mix=0.8, JP_Stereo_Width=1.0).flt(1, 1, 4500, 0.1).env(600, 900, 0.85, 1500).fx(1, 4, 0, 0.4, 0.25, 0.4, 0.5, 0.5).fx(2, 8, 0, 0.4, 0.8, 0.5, 0.3, 1.0)
new("Pads", "Organ Pad").o(1, Source=9, Additive_Spectrum_A=3, Additive_Spectrum_B=7, Additive_Morph=0.4, Additive_Partials=24, Additive_Stereo_Spread=0.6, Additive_Shimmer=0.2).env(500, 900, 0.9, 1200).fx(1, 4, 0, 0.35, 0.3, 0.4, 0.5, 0.5).fx(2, 8, 0, 0.3, 0.7, 0.5, 0.3, 1.0)
new("Pads", "Bell Pad").o(1, Source=9, Additive_Spectrum_A=4, Additive_Spectrum_B=5, Additive_Morph=0.3, Additive_Partials=28, Additive_Inharmonicity=0.25, Additive_Partial_Decay=0.3, Additive_Shimmer=0.4).env(300, 1000, 0.7, 2000).fx(1, 3, 0, 0.3, 0.5, 0.4, 0.6, 1.0, 0.2).fx(2, 8, 3, 0.45, 0.85, 0.5, 0.3, 1.0)
new("Pads", "Terrain Drift").o(1, Source=2, Terrain_A=19, Terrain_B=31, Terrain_Morph_A_to_B=0.5, Terrain_Scale=0.3, Terrain_Smooth=0.6, Terrain_Move_Depth=0.3, Terrain_Move_Rate=0.3, Level=0.7).flt(1, 1, 3500, 0.15).env(1000, 900, 0.85, 1800).fx(1, 4, 0, 0.35, 0.25, 0.4, 0.5, 0.5).fx(2, 8, 0, 0.4, 0.8, 0.5, 0.3, 1.0)
new("Pads", "Wide Wavetable Pad", wt=TABLE["Wide Wavetable Pad"]).o(1, Source=0, WT_Position=0.4, Unison_Voices=6, Unison_Detune=0.3, Unison_Width=1.0, Level=0.65).flt(1, 1, 3800, 0.15).env(900, 900, 0.85, 1600).mod(1, "OSC 1 Position / Terrain Scale", 0.3).g(LFO_1_Rate=0.15).fx(1, 8, 0, 0.4, 0.8, 0.5, 0.3, 1.0)
new("Pads", "Swarm Strings").o(1, Source=14, Swarm_Partials=14, Swarm_Order=0.5, Swarm_Wander=0.35, Swarm_Speed=0.2, Swarm_Spread=0.6, Swarm_Tilt=-0.2, Swarm_Width=0.9, Unison_Voices=3, Unison_Detune=0.15).flt(1, 1, 4500, 0.1).env(800, 900, 0.9, 1500).fx(1, 4, 0, 0.35, 0.25, 0.4, 0.5, 0.5).fx(2, 8, 0, 0.35, 0.75, 0.5, 0.3, 1.0)
new("Pads", "Piper Drone Pad").o(1, Source=13, Level=0.5, Bagpipe_Scale=2, Bagpipe_Drone_Chord=3, Bagpipe_Drone_Level=0.9, Bagpipe_Colour_Mix=0.6).env(1100, 900, 0.9, 2000).fx(1, 8, 0, 0.45, 0.8, 0.5, 0.3, 1.0)
# ---- Plucks
wt(1, "Plucks", "Soft Pluck", 0.1, Unison_Voices=2, Unison_Detune=0.1).flt(1, 0, 3500, 0.2, 0.0).o(1, Filter_EG_Int=0.5, Filter_EG_Decay=250, Filter_EG_Sustain=0.0).env(1, 350, 0.0, 250).fx(1, 3, 0, 0.25, 0.4, 0.4, 0.6, 1.0, 0.2).fx(2, 8, 0, 0.2, 0.5, 0.5, 0.3, 1.0)
wt(1, "Plucks", "Digital Pluck", 0.5, 8, 0.4).flt(1, 1, 4500, 0.25).o(1, Filter_EG_Int=0.4, Filter_EG_Decay=180, Filter_EG_Sustain=0.0).env(1, 280, 0.0, 200).fx(1, 3, 0, 0.3, 0.4, 0.4, 0.6, 1.0, 0.2)
new("Plucks", "Juno Pluck").o(1, Source=4, Juno_Saw_Level=0.2, Juno_Pulse_Level=0.8, Juno_Pulse_Width=0.3, Juno_Sub_Level=0.2).flt(1, 1, 1800, 0.25).o(1, Filter_EG_Int=0.55, Filter_EG_Decay=280, Filter_EG_Sustain=0.0).env(1, 400, 0.0, 250).fx(1, 4, 0, 0.3, 0.3, 0.4, 0.5, 0.5)
new("Plucks", "Bell Pluck").o(1, Source=9, Additive_Spectrum_A=4, Additive_Spectrum_B=4, Additive_Partials=20, Additive_Inharmonicity=0.3, Additive_Partial_Decay=0.6).env(1, 1200, 0.0, 900).fx(1, 3, 0, 0.3, 0.5, 0.4, 0.6, 1.0, 0.2).fx(2, 8, 0, 0.3, 0.7, 0.5, 0.3, 1.0)
new("Plucks", "Terrain Pluck").o(1, Source=2, Terrain_A=9, Terrain_B=3, Terrain_Morph_A_to_B=0.5, Terrain_Scale=0.4, Terrain_Smooth=0.5).flt(1, 1, 3500, 0.2).o(1, Filter_EG_Int=0.4, Filter_EG_Decay=220, Filter_EG_Sustain=0.0).env(1, 350, 0.0, 250).fx(1, 3, 0, 0.25, 0.4, 0.4, 0.6, 1.0, 0.2)
new("Plucks", "Marimba Resonator", wt=TABLE["Marimba Resonator"]).o(1, Source=0, WT_Position=0.0, Resonator_On=1, Resonator_Model=6, Resonator_Decay=1.2, Resonator_Material=0.5, Resonator_Mix=1.0, Level=1.0).env(1, 2500, 0.0, 600).g(Out_Gain=2.0, Master=1.0).fx(1, 8, 0, 0.2, 0.5, 0.5, 0.3, 1.0)
new("Plucks", "String Resonator", wt=TABLE["String Resonator"]).o(1, Source=0, WT_Position=0.0, Warp_1_Mode=4, Warp_1_Amount=0.5, Resonator_On=1, Resonator_Model=0, Resonator_Decay=2.5, Resonator_Material=0.6, Resonator_Mix=1.0, Level=1.0).env(1, 3500, 0.0, 800).g(Out_Gain=2.0, Master=1.0).fx(1, 8, 0, 0.2, 0.6, 0.5, 0.3, 1.0)
new("Plucks", "Swarm Pluck").o(1, Source=14, Swarm_Partials=10, Swarm_Order=0.8, Swarm_Wander=0.1, Swarm_Spread=0.4).flt(1, 1, 3500, 0.2).o(1, Filter_EG_Int=0.5, Filter_EG_Decay=240, Filter_EG_Sustain=0.0).env(1, 400, 0.0, 300).fx(1, 3, 0, 0.3, 0.4, 0.4, 0.6, 1.0, 0.2)
# ---- Keys
new("Keys", "Electric Keys").o(1, Source=9, Additive_Spectrum_A=2, Additive_Spectrum_B=4, Additive_Morph=0.3, Additive_Partials=12, Additive_Tilt=-0.3, Additive_Partial_Decay=0.5).env(2, 1500, 0.35, 350).fx(1, 4, 0, 0.35, 0.3, 0.4, 0.5, 0.5).fx(2, 8, 0, 0.2, 0.5, 0.5, 0.3, 1.0)
new("Keys", "Pulse Keys").o(1, Source=4, Juno_Saw_Level=0.0, Juno_Pulse_Level=0.8, Juno_Pulse_Width=0.5, Juno_Sub_Level=0.3, Juno_PWM_Depth=0.2).flt(1, 1, 2500, 0.15).o(1, Filter_EG_Int=0.3, Filter_EG_Decay=500, Filter_EG_Sustain=0.2).env(2, 800, 0.4, 250).fx(1, 4, 0, 0.3, 0.3, 0.4, 0.5, 0.5)
new("Keys", "Glass Keys").o(1, Source=9, Additive_Spectrum_A=4, Additive_Spectrum_B=2, Additive_Morph=0.4, Additive_Partials=16, Additive_Inharmonicity=0.1, Additive_Partial_Decay=0.4).env(2, 1800, 0.3, 500).fx(1, 4, 0, 0.3, 0.3, 0.4, 0.5, 0.5).fx(2, 8, 0, 0.3, 0.7, 0.5, 0.3, 1.0)
# ---- Textures
new("Textures", "Terrain Motion").o(1, Source=2, Terrain_A=5, Terrain_B=17, Terrain_Morph_A_to_B=0.5, Terrain_Move_Depth=0.8, Terrain_Move_Rate=0.4, Terrain_Orbit_Radius_X=0.8, Terrain_Orbit_Radius_Y=0.5, Level=0.7).flt(1, 1, 4000, 0.2).env(1200, 900, 0.9, 2000).fx(1, 8, 0, 0.45, 0.85, 0.5, 0.3, 1.0)
new("Textures", "Shimmer Additive").o(1, Source=9, Additive_Spectrum_A=7, Additive_Spectrum_B=4, Additive_Morph=0.5, Additive_Partials=40, Additive_Shimmer=0.8, Additive_Shimmer_Rate=3.0, Additive_Stereo_Spread=0.9, Level=0.65).env(1500, 900, 0.9, 2500).fx(1, 8, 3, 0.5, 0.85, 0.5, 0.3, 1.0)
new("Textures", "Drone Swarm").o(1, Source=14, Octave=-1, Swarm_Partials=16, Swarm_Order=0.1, Swarm_Wander=0.5, Swarm_Speed=0.1, Swarm_Spread=0.9, Swarm_Width=1.0, Level=0.7).flt(1, 1, 1800, 0.2).env(2000, 1000, 0.9, 3000).mod(1, "OSC 1 Cutoff", 0.4).g(LFO_1_Rate=0.07).fx(1, 8, 3, 0.5, 0.9, 0.5, 0.3, 1.0)
new("Textures", "Wavetable Morph", wt=TABLE["Wavetable Morph"]).o(1, Source=0, WT_Position=0.1, Unison_Voices=4, Unison_Detune=0.25, Unison_Width=1.0, Level=0.65).env(1100, 900, 0.9, 1800).mod(1, "OSC 1 Position / Terrain Scale", 0.8).g(LFO_1_Rate=0.12).fx(1, 4, 0, 0.35, 0.25, 0.4, 0.5, 0.5).fx(2, 8, 0, 0.4, 0.8, 0.5, 0.3, 1.0)
new("Textures", "Phaser Pad").o(1, Source=7, JP_Waveform=6, JP_Super_Saw_Detune=0.6, JP_Stereo_Width=1.0, Level=0.6).env(1000, 900, 0.9, 1800).fx(1, 6, 0, 0.6, 0.3, 0.5, 0.5, 0.5).fx(2, 8, 0, 0.4, 0.8, 0.5, 0.3, 1.0)
new("Textures", "Granular Cloud FX").o(1, Source=14, Swarm_Order=0.15, Swarm_Wander=0.6, Swarm_Speed=0.3, Swarm_Spread=1.0, Swarm_Width=1.0, Level=0.6).env(1500, 900, 0.9, 2500).fx(1, 29, 0, 0.7, 0.5, 0.5, 0.5, 0.5, 0.5).fx(2, 8, 0, 0.4, 0.85, 0.5, 0.3, 1.0)
# ---- Drums
new("Drums", "Kick Punch").o(1, Source=5, Kick_Decay=380, Kick_Pitch_Sweep=3.5, Kick_Sweep_Time=45, Kick_Click_Level=0.5, Kick_Punch=0.7, Kick_Drive=0.35).env(1, 500, 1.0, 120)
new("Drums", "Kick Deep Sub").o(1, Source=5, Kick_Decay=1400, Kick_Pitch_Sweep=1.8, Kick_Sweep_Time=120, Kick_Sub_Level=0.8, Kick_Click_Level=0.1, Kick_Tone=0.1).env(1, 1800, 1.0, 250)
new("Drums", "Kick Distorted").o(1, Source=5, Kick_Decay=600, Kick_Pitch_Sweep=4.0, Kick_Sweep_Time=70, Kick_Drive=0.85, Kick_Drive_Curve=2.0, Kick_Click_Level=0.4).env(1, 800, 1.0, 150).fx(1, 1, 0, 0.4, 0.4)
new("Drums", "Kick Tight Click").o(1, Source=5, Kick_Decay=220, Kick_Pitch_Sweep=4.5, Kick_Sweep_Time=30, Kick_Click_Level=0.8, Kick_Click_Tone=0.8, Kick_Punch=0.5).env(1, 300, 1.0, 80)
new("Drums", "Kick Mode 2").o(1, Source=5, Kick_Mode=2, Kick_Decay=700, Kick_Pitch_Sweep=3.0, Kick_Noise_Level=0.15, Kick_Character=0.7).env(1, 900, 1.0, 150)
new("Drums", "Tom Kick").o(1, Source=5, Kick_Decay=900, Kick_Pitch_Sweep=1.2, Kick_Sweep_Time=200, Kick_Tune=7, Kick_Click_Level=0.2).env(1, 1100, 1.0, 200).fx(1, 8, 0, 0.15, 0.4, 0.5, 0.3, 1.0)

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
