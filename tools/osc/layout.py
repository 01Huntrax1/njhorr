"""Single source of truth for the 6-slot oscillator layout (DSP ids, UI specs)."""
OSC_COUNT = 6
BASE = 1000          # first oscillator parameter id
STRIDE = 64          # ids (and op[] entries) per oscillator
FM_BASE = 1400       # 6x6 frequency modulation matrix: FM_BASE + 6*src + dst
PM_BASE = 1440       # 6x6 phase modulation matrix: PM_BASE + 6*src + dst
PD_BASE = 1480       # 6x6 phase distortion matrix: PD_BASE + 6*src + dst
RM_BASE = 1520       # 6x6 ring modulation matrix: RM_BASE + 6*src + dst
AM_BASE = 1560       # 6x6 amplitude modulation matrix: AM_BASE + 6*src + dst
OSC_STRIDE_NAMES = ["OSC %d" % (i + 1) for i in range(OSC_COUNT)]
FILTER_TYPES = ["LP24", "LP12", "HP12", "BP12", "LP6", "LP18", "HP6", "HP18", "HP24", "BP24", "Notch12", "Notch24",
    "Peak", "LowShelf", "HighShelf", "Allpass", "Ladder", "Diode", "Acid", "Dirty LP", "Comb+", "Comb-", "Phaser", "Vowel",
    "MG Low 6", "MG Low 12", "MG Low 18", "MG Low 24", "Flange+", "Flange-"]
DIST_TYPES = ["Off", "Soft", "Tube", "Hard", "Fold", "Sine", "Crunch", "Wavedistortion"]
SRC_TYPES = ["Wavetable", "Sampler", "Wave Terrain", "Physical", "Alpha Juno", "Kick", "Waveguide", "JP-8080", "Granular", "Additive", "Modal Drum", "Spectral", "SoundFont", "Bagpipe", "Swarm"]
TERRAINS = ["Sine Product", "Ripples", "Saddle", "Chebyshev", "Checker", "Spiral", "Diamond", "Interference", "Lattice", "Bumps", "Fractal", "Twist", "Bessel", "Sawtooth", "Triangle Grid", "Hyperbola", "Rose", "Galaxy", "Moire", "Plasma", "Crosshatch", "Ridges", "Pinch", "Terraces", "Chirp Lens", "Beats", "Fold Field", "Squares", "Lattice Fold", "Chaos", "Harmonic Sum", "Vortex", "Square Rings", "Wave Packet", "Zigzag", "Rosette"]
WF_LAWS = ["Linear", "Bipolar", "dB"]
PHY_MODELS = ["String", "Beam", "Squared", "Membrane", "Plate", "Drumhead", "Marimba", "Open Tube", "Closed Tube"]
# order of the three pre-matrix stages (F = filter, D = distortion, R = resonator); index = stage order table row in the DSP
CHAIN_ORDERS = ["Filter > Dist > Reso", "Dist > Filter > Reso", "Filter > Reso > Dist", "Reso > Filter > Dist", "Dist > Reso > Filter", "Reso > Dist > Filter"]
OUTS = ["Main", "Bus 1", "Bus 2"]
# k, key, label, short, min, max, init, unit, kind(sld/btn/sel/stp), step
# kind: sld = continuous, stp = integer stepper, btn = buttons, sel = dropdown
PARAMS = [
 (0,  "type",   "Source",        "Source",    0, 14, 0, "", "sel", SRC_TYPES),
 (1,  "level",  "Level",         "Level",     0, 1, 0.0, "", "sld", None),
 (2,  "pan",    "Pan",           "Pan",      -1, 1, 0, "", "sld", None),
 (3,  "out",    "Output",        "Output",    0, 2, 0, "", "btn", OUTS),
 (4,  "oct",    "Octave",        "Octave",   -4, 4, 0, "oct", "stp", None),
 (5,  "semi",   "Semi",          "Semi",    -12, 12, 0, "", "stp", None),
 (6,  "fine",   "Fine",          "Fine",   -100, 100, 0, "ct", "sld", None),
 (7,  "track",  "Key Track",     "Key Track", 0, 1, 1, "", "btn", ["Off", "On"]),
 (8,  "phase",  "Start Phase",   "Phase",     0, 1, 0, "", "sld", None),
 (9,  "rphase", "Random Phase",  "Rand Phase",0, 1, 0, "", "btn", ["Off", "On"]),
 (10, "wpos",   "WT Position",   "Position",  0, 1, 0, "", "sld", None),
 (11, "wsize",  "WT Frame Size", "Frame Size",0, 4, 3, "", "sel", ["256", "512", "1024", "2048", "4096"]),
 (12, "root",   "Root Note",     "Root Note", 0, 127, 60, "", "stp", None),
 (13, "uvox",   "Unison Voices", "Voices",    1, 16, 1, "", "stp", None),
 (14, "udet",   "Unison Detune", "Detune",    0, 1, 0.25, "", "sld", None),
 (15, "ublend", "Unison Blend",  "Blend",     0, 1, 1, "", "sld", None),
 (16, "uwid",   "Unison Width",  "Width",     0, 1, 0.75, "", "sld", None),
 (17, "ustyle", "Unison Style",  "Detune Curve", 0, 5, 0, "", "btn", ["Lin", "Exp", "Inv", "Rnd", "Super", "Hyper"]),
 (28, "udrift", "Unison Drift",  "Drift",     0, 1, 0, "", "sld", None),    # slow random pitch wander per unison voice (up to about 12 cents)
 (29, "uphase", "Unison Phase",  "Phase Spread", 0, 1, 0, "", "sld", None), # random start phase per unison voice
 (18, "w1m",    "Warp 1 Mode",   "Warp 1",    0, 17, 0, "", "sel", None),   # labels in UI (WARP_MODES)
 (19, "w1a",    "Warp 1 Amount", "Warp 1 Amt",0, 1, 0.5, "", "sld", None),
 (20, "w2m",    "Warp 2 Mode",   "Warp 2",    0, 17, 0, "", "sel", None),
 (21, "w2a",    "Warp 2 Amount", "Warp 2 Amt",0, 1, 0.5, "", "sld", None),
 (22, "sstart", "Sample Start",  "Start",     0, 1, 0, "", "sld", None),
 (23, "sloop",  "Sample Loop",   "Loop",      0, 1, 0, "", "btn", ["Off", "On"]),
 (24, "tterr",   "Terrain A",     "Terrain",   0, 35, 0, "", "sel", TERRAINS),
 (25, "tscale",  "Terrain Scale", "Scale",     0, 1, 0.5, "", "sld", None),   # 0.25 .. 4 times the terrain's features (exponential)
 (26, "twarp",   "Terrain Warp",  "Warp",      0, 1, 0, "", "sld", None),
 (27, "tfold",   "Terrain Fold",  "Fold",      0, 1, 0, "", "sld", None),
 (30, "fon",    "Filter On",     "Filter",    0, 1, 1, "", "btn", ["Off", "On"]),
 (31, "ftype",  "Filter Type",   "Type",      0, 30, 0, "", "sel", None),
 (32, "fcut",   "Filter Cutoff", "Cutoff",   20, 18000, 8000, "Hz", "sld", None),
 (33, "fres",   "Filter Resonance", "Resonance", 0, 1, 0.25, "", "sld", None),
 (34, "fdrv",   "Filter Drive",  "Drive",     0, 1, 0, "", "sld", None),
 (35, "fkey",   "Filter Key Track", "Key Track", 0, 1, 0.5, "", "sld", None),
 (36, "feg",    "Filter EG Int", "EG Int",   -1, 1, 0, "", "sld", None),
 (37, "fvel",   "Filter Velocity", "Velocity", 0, 1, 0, "", "sld", None),
 (38, "fatk",   "Filter EG Attack",  "Attack",   0, 5000, 0, "ms", "sld", None),
 (39, "fdec",   "Filter EG Decay",   "Decay",   10, 5000, 300, "ms", "sld", None),
 (40, "fsus",   "Filter EG Sustain", "Sustain",  0, 1, 0, "", "sld", None),
 (41, "frel",   "Filter EG Release", "Release",  5, 5000, 250, "ms", "sld", None),
 (42, "dtype",  "Distortion Type",  "Type",      0, 7, 0, "", "sel", DIST_TYPES),
 (43, "ddrv",   "Distortion Drive", "Drive",     0, 1, 0.3, "", "sld", None),
 (44, "dmix",   "Distortion Mix",   "Mix",       0, 1, 1, "", "sld", None),
 (48, "freq",   "Frequency", "Frequency", 0, 1, 0, "", "sld", None),   # 0 = Off (key pitch), else fixed 20 Hz .. 20 kHz
 (46, "wfpos",  "Wavefilter Position", "Table Pos", 0, 1, 0, "", "sld", None),
 (47, "wdpos",  "Wavedistortion Position", "Table Pos", 0, 1, 0, "", "sld", None),
 (49, "wfmix",  "Wavefilter Mix",      "Mix",       0, 1, 1, "", "sld", None),
 (50, "wfrange","Wavefilter Range",    "Range",     2, 14, 8, "oct", "sld", None),   # octaves covered by the table frame around the cutoff
 (51, "wfwarp", "Wavefilter Warp",     "Warp",     -1, 1, 0, "", "sld", None),     # bends the frequency axis (+: wider centre, -: wider edges)
 (52, "wfcont", "Wavefilter Contrast", "Contrast", -1, 1, 0, "", "sld", None),     # gains ^ (2 ^ (1.5 * contrast))
 (53, "wftilt", "Wavefilter Tilt",     "Tilt",     -1, 1, 0, "", "sld", None),     # +-6 dB per octave around the cutoff
 (54, "wfspr",  "Wavefilter Spread",   "Spread",    0, 1, 0, "", "sld", None),     # axis shifted down for the left, up for the right channel (+-1 octave)
 (55, "wflaw",  "Wavefilter Gain Law", "Gain Law",  0, 2, 0, "", "sel", WF_LAWS),  # table value -> gain
 (45, "dpos",   "Pre-Matrix Order", "Order", 0, 5, 0, "", "sel", CHAIN_ORDERS),   # order of the three stages between the source and the FM / PM matrix
 # resonator stage: the modal resonators of the Physical source (16 modes) as an effect, tuned to the played key
 (56, "rson",   "Resonator On",           "On",       0, 1, 0, "", "btn", ["Off", "On"]),
 (57, "rsmod",  "Resonator Model",        "Model",    0, 8, 0, "", "sel", PHY_MODELS),
 (58, "rsdec",  "Resonator Decay",        "Decay",    0.02, 20, 1.0, "s", "sld", None),
 (59, "rsmat",  "Resonator Material",     "Material", 0, 1, 0.5, "", "sld", None),
 (60, "rshit",  "Resonator Position",     "Position", 0, 1, 0.3, "", "sld", None),
 (61, "rsinh",  "Resonator Inharmonicity","Inharm",   0, 1, 0, "", "sld", None),
 (62, "rstune", "Resonator Tune",         "Tune",    -24, 24, 0, "st", "sld", None),
 (63, "rsmix",  "Resonator Mix",          "Mix",      0, 1, 0.5, "", "sld", None),
]
K = {p[1]: p[0] for p in PARAMS}

# mod matrix destinations
MOD_DST_GLOBAL = ["Pitch (all)", "Amp", "Pan", "Drive", "Out Gain"]   # indices 1..5
MOD_DST_OSC = ["Pitch", "Level", "Pan", "Position / Harm", "Warp 1 / Timbre", "Warp 2 / Morph", "Cutoff", "Reso", "Dist Drive"]
def dst_index(o, j): return 6 + 9 * o + j
N_DST = 6 + 9 * OSC_COUNT   # 60 (osc / global destinations); 60..167 = FM 60+n, PM 96+n, PD 132+n (n = 6*src + dst)
N_TBL_DST = N_DST + 108   # 168..179: Wavefilter / Wavedistortion table position of OSC 1..6 (168 + 2 * o, 169 + 2 * o)
N_FREQ_DST = N_TBL_DST + 12    # 180..185: oscillator Frequency knob of OSC 1..6 (the Freq modulators only reach these and the cutoffs)
N_RM_DST = N_FREQ_DST + 6      # 186..221: RM 186 + n, 222..257: AM 222 + n (n = 6 * src + dst)
N_DST_ALL = N_DST + 108 + 12 + 6 + 72
FRQ_BASE = 1600                 # Freq modulator m: rate (ms), transpose (semitones), retrig, loop = FRQ_BASE + 4 * m + 0..3
def pid(o, k): return BASE + STRIDE * o + k
def fm_id(src, dst): return FM_BASE + 6 * src + dst
def pm_id(src, dst): return PM_BASE + 6 * src + dst
def pd_id(src, dst): return PD_BASE + 6 * src + dst
def rm_id(src, dst): return RM_BASE + 6 * src + dst
def am_id(src, dst): return AM_BASE + 6 * src + dst

# Physical modelling source (Source = Physical, modal resonators in the style of RipplerX), implemented by tools/phys/build_phys.py.
# Parameter id of slot o: PHY_BASE + PHY_STRIDE * o + j.  j, key, name, short, min, max, init, unit, kind, options
PHY_BASE = 1700
PHY_STRIDE = 32
PHY_COUPLING = ["Parallel", "Serial"]
JUNO_RANGES = ["16'", "8'", "4'"]
JUNO_PULSE = ["Pulse 1", "Pulse 2", "Pulse 3"]
JUNO_SAW = ["Saw 1", "Saw 2", "Saw 3", "Saw 4", "Saw 5"]
JUNO_SUB = ["Sub 1", "Sub 2", "Sub 3", "Sub 4", "Sub 5", "Sub 6"]
JUNO_PWMS = ["LFO", "Env", "Manual"]
PHY = [
 (0,  "phmix",  "Noise vs Mallet",      "Noise",     0, 1, 0.25, "", "sld", None),
 (1,  "phhard", "Mallet Hardness",      "Hardness",  0, 1, 0.6, "", "sld", None),
 (2,  "phntim", "Noise Time",           "Noise Time", 2, 3000, 60, "ms", "sld", None),
 (3,  "phmodA", "A Model",              "Model",     0, 8, 0, "", "sel", PHY_MODELS),
 (4,  "phdecA", "A Decay",              "Decay",     0.02, 20, 2.5, "s", "sld", None),
 (5,  "phmatA", "A Material",           "Material",  0, 1, 0.5, "", "sld", None),
 (6,  "phhitA", "A Hit Position",       "Hit",       0, 1, 0.3, "", "sld", None),
 (7,  "phinhA", "A Inharmonicity",      "Inharm",    0, 1, 0.0, "", "sld", None),
 (8,  "phmodB", "B Model",              "Model",     0, 8, 3, "", "sel", PHY_MODELS),
 (9,  "phdecB", "B Decay",              "Decay",     0.02, 20, 1.5, "s", "sld", None),
 (10, "phmatB", "B Material",           "Material",  0, 1, 0.5, "", "sld", None),
 (11, "phhitB", "B Hit Position",       "Hit",       0, 1, 0.3, "", "sld", None),
 (12, "phinhB", "B Inharmonicity",      "Inharm",    0, 1, 0.0, "", "sld", None),
 (13, "phtunB", "B Tune",               "Tune",      -24, 24, 12, "st", "sld", None),
 (14, "phbal",  "A / B Balance",        "A / B",     0, 1, 0.35, "", "sld", None),
 (15, "phser",  "Coupling",             "Coupling",  0, 1, 0, "", "btn", PHY_COUPLING),
 # Alpha Juno style DCO (Source = Juno DCO), implemented by tools/phys/build_juno.py; the second half of the same id block
 (16, "jsaw",   "Juno Saw Level",       "Saw",       0, 1, 0.8, "", "sld", None),
 (17, "jpulse", "Juno Pulse Level",     "Pulse",     0, 1, 0.0, "", "sld", None),
 (18, "jwidth", "Juno Pulse Width",     "Width",     0, 1, 0.5, "", "sld", None),
 (19, "jpwm",   "Juno PWM Depth",       "PWM Depth", 0, 1, 0.0, "", "sld", None),
 (20, "jpwmr",  "Juno PWM Rate",        "PWM Rate",  0.1, 20, 1.5, "Hz", "sld", None),
 (21, "jsub",   "Juno Sub Level",       "Sub",       0, 1, 0.5, "", "sld", None),
 (22, "jnoise", "Juno Noise Level",     "Noise",     0, 1, 0.0, "", "sld", None),
 (23, "jrange", "Juno Range",           "Range",     0, 2, 1, "", "btn", JUNO_RANGES),
 (24, "jdrift", "Juno Drift",           "Drift",     0, 1, 0.2, "", "sld", None),
 (25, "jcurve", "Juno Saw Curve",       "Curve",     0, 1, 0.3, "", "sld", None),
 (26, "jptype", "Juno Pulse Wave",      "Pulse Wave", 0, 2, 0, "", "sel", JUNO_PULSE),
 (27, "jstype", "Juno Saw Wave",        "Saw Wave",  0, 4, 0, "", "sel", JUNO_SAW),
 (28, "jbtype", "Juno Sub Wave",        "Sub Wave",  0, 5, 0, "", "sel", JUNO_SUB),
 (29, "jpwms",  "Juno PWM Source",      "PWM Source", 0, 2, 0, "", "btn", JUNO_PWMS),
 (30, "jvib",   "Juno Vibrato",         "Vibrato",   0, 1, 0.0, "", "sld", None),
]
def phy_id(o, j): return PHY_BASE + PHY_STRIDE * o + j

# ---- mod matrix: 20 original slots (ids 307.. / 472..) + slots 21..MOD_SLOTS_MAX at MODX_BASE + 3 * (s - 20)  (s = 0-based slot index)
MOD_SLOTS_MAX = 256
MODX_BASE = 4000
def mod_slot_base(s): return 307 + 3 * s if s < 10 else (472 + 3 * (s - 10) if s < 20 else MODX_BASE + 3 * (s - 20))
# destinations 258..443: Physical / Alpha Juno parameter j (0..30) of slot o  ->  258 + 31 * o + j
PHY_DST_BASE = 258
def phydst(o, j): return PHY_DST_BASE + 31 * o + j
# Kick source (tools/kick/build_kick.py): parameter j (0..15) of slot o has the id KICK_BASE + 16 * o + j and the mod destination 444 + 16 * o + j
KICK_BASE = 1900
KICK_STRIDE = 16
KICK_MODES = ["Classic", "808", "Punch", "Hardstyle"]
KICK_CURVES = ["Hard Clip", "Tanh", "Atan", "Log", "Exp", "Poly"]
KICK = [
 (0,  "kmode",   "Kick Mode",          "Mode",        0, 3, 0, "", "sel", KICK_MODES),
 (1,  "ksweep",  "Kick Pitch Sweep",   "Sweep",       0, 6, 2.5, "oct", "sld", None),
 (2,  "kstime",  "Kick Sweep Time",    "Sweep Time",  5, 1000, 60, "ms", "sld", None),
 (3,  "kscurve", "Kick Sweep Curve",   "Curve",       0, 1, 0.5, "", "sld", None),
 (4,  "kdec",    "Kick Decay",         "Decay",       20, 3000, 450, "ms", "sld", None),
 (5,  "ktone",   "Kick Tone",          "Tone",        0, 1, 0.3, "", "sld", None),
 (6,  "kclick",  "Kick Click Level",   "Click",       0, 1, 0.35, "", "sld", None),
 (7,  "kcltone", "Kick Click Tone",    "Click Tone",  0, 1, 0.5, "", "sld", None),
 (8,  "knoise",  "Kick Noise Level",   "Noise",       0, 1, 0.0, "", "sld", None),
 (9,  "kdrive",  "Kick Drive",         "Drive",       0, 1, 0.2, "", "sld", None),
 (10, "kdtype",  "Kick Drive Curve",   "Curve",       0, 5, 1, "", "sel", KICK_CURVES),
 (11, "ksub",    "Kick Sub Level",     "Sub",         0, 1, 0.0, "", "sld", None),
 (12, "kpunch",  "Kick Punch",         "Punch",       0, 1, 0.3, "", "sld", None),
 (13, "ktune",   "Kick Tune",          "Tune",       -24, 24, 0, "st", "sld", None),
 (14, "kcldec",  "Kick Click Decay",   "Click Decay", 1, 40, 6, "ms", "sld", None),
 (15, "kchar",   "Kick Character",     "Character",   0, 1, 0.5, "", "sld", None),
]
def kick_id(o, j): return KICK_BASE + KICK_STRIDE * o + j
KICK_DST_BASE = PHY_DST_BASE + 31 * OSC_COUNT   # 444
def kickdst(o, j): return KICK_DST_BASE + KICK_STRIDE * o + j
# Wave Terrain extras (tools/osc/build_ter.py): parameter j (0..15) of slot o has the id TER_BASE + 16 * o + j and the mod destination 540 + 16 * o + j
TER_BASE = 2100
TER_STRIDE = 16
TER = [
 (0,  "tcx",     "Terrain Orbit Center X", "Center X",   -1, 1, 0.0, "", "sld", None),
 (1,  "tcy",     "Terrain Orbit Center Y", "Center Y",   -1, 1, 0.0, "", "sld", None),
 (2,  "trx",     "Terrain Orbit Radius X", "Radius X",    0, 1, 0.6, "", "sld", None),
 (3,  "try",     "Terrain Orbit Radius Y", "Radius Y",    0, 1, 0.6, "", "sld", None),
 (4,  "trot",    "Terrain Orbit Rotation", "Rotation",    0, 1, 0.0, "", "sld", None),
 (5,  "tratio",  "Terrain Orbit Ratio",    "Y : X",       0.25, 8, 1.0, "", "sld", None),
 (6,  "tphase",  "Terrain Orbit Phase",    "Phase",       0, 1, 0.0, "", "sld", None),
 (7,  "tshape",  "Terrain Orbit Shape",    "Shape",       0, 1, 0.0, "", "sld", None),
 (8,  "tmrate",  "Terrain Move Rate",      "Move Rate",   0.05, 20, 1.0, "Hz", "sld", None),
 (9,  "tmdep",   "Terrain Move Depth",     "Move Depth",  0, 1, 0.0, "", "sld", None),
 (10, "tterr2",  "Terrain B",              "Terrain B",   0, 35, 1, "", "sel", TERRAINS),
 (11, "tmorph",  "Terrain Morph A to B",   "Morph",       0, 1, 0.0, "", "sld", None),
 (12, "tsmooth", "Terrain Smooth",         "Smooth",      0, 1, 0.3, "", "sld", None),
 (13, "tdrive",  "Terrain Drive",          "Drive",       0, 1, 0.0, "", "sld", None),
 (14, "tbits",   "Terrain Bit Depth",      "Bits",        2, 16, 16, "", "sld", None),
 (15, "tvel",    "Terrain Velocity to Radius", "Vel > Radius", -1, 1, 0.0, "", "sld", None),
]
def ter_id(o, j): return TER_BASE + TER_STRIDE * o + j
TER_DST_BASE = KICK_DST_BASE + KICK_STRIDE * OSC_COUNT   # 540
def terdst(o, j): return TER_DST_BASE + TER_STRIDE * o + j
# Waveguide source (tools/osc/build_wg.py): parameter j (0..15) of slot o has the id WG_BASE + 16 * o + j and the mod destination 636 + 16 * o + j
WG_BASE = 2200
WG_STRIDE = 16
WG_MODELS = ['Karplus-Strong', 'Bowed String', 'Clarinet', 'Banded Waveguide', 'Drum', 'Lute', 'Psaltery', 'Dulcimer', 'Rebec', 'Hurdy-Gurdy', 'Shawm', 'Crumhorn', 'Bagpipe', 'Recorder', 'Tabor', 'Handbell', 'Medieval Harp']
WG = [
 (0,  "wmodel",   "Waveguide Model",       "Model",       0, 16, 0, "", "sel", WG_MODELS),
 (1,  "wdecay",   "Waveguide Decay",       "Decay",       0, 1, 0.5, "", "sld", None),    # 0.05 .. 20 s (exponential)
 (2,  "wtone",    "Waveguide Tone",        "Tone",        0, 1, 0.6, "", "sld", None),    # brightness of the loop damping
 (3,  "wexc",     "Waveguide Excite",      "Excite",      0, 1, 0.6, "", "sld", None),    # pluck / mallet hardness, bow pressure, breath pressure
 (4,  "wpos",     "Waveguide Position",    "Position",    0, 1, 0.3, "", "sld", None),    # pluck / strike / bow position, reed stiffness
 (5,  "wnoise",   "Waveguide Noise",       "Noise",       0, 1, 0.2, "", "sld", None),
 (6,  "wnl",      "Waveguide Nonlinear",   "Nonlinear",   0, 1, 0.0, "", "sld", None),    # saturation / bow offset / reed offset
 (7,  "wstretch", "Waveguide Stretch",     "Stretch",     0, 1, 0.0, "", "sld", None),    # string stiffness / mode ratios / membrane stiffness
 (8,  "watk",     "Waveguide Attack",      "Attack",      0, 1, 0.2, "", "sld", None),    # bow / breath attack 5 ms .. 1 s
 (9,  "wsnare",   "Waveguide Snare",       "Snare",       0, 1, 0.0, "", "sld", None),
 (10, "wbody",    "Waveguide Body",        "Body",        0, 1, 0.0, "", "sld", None),
 (11, "wbodyf",   "Waveguide Body Tune",   "Body Tune",   0, 1, 0.4, "", "sld", None),
 (12, "wvel",     "Waveguide Velocity",    "Vel > Excite", 0, 1, 0.5, "", "sld", None),
 (13, "wdrive",   "Waveguide Drive",       "Drive",       0, 1, 0.0, "", "sld", None),
 (14, "wglide",   "Waveguide Tension",     "Tension",     0, 1, 0.0, "", "sld", None),    # pitch rises with the vibration energy (tension modulation)
 (15, "wktrack",  "Waveguide Key Decay",   "Key Decay",   0, 1, 0.3, "", "sld", None),    # higher notes decay faster
]
# labels of parameters 1..15 per model ("" = not used by the model)
WG_LABELS = [
 ['Decay', 'Tone', 'Hardness', 'Pluck Pos', 'Pluck Noise', 'Saturation', 'Stiffness', '', '', 'Body', 'Body Tune', 'Vel > Excite', 'Drive', 'Tension', 'Key Decay'],
 ['Loss', 'Bridge Tone', 'Bow Pressure', 'Bow Pos', 'Bow Noise', 'Bow Offset', '', 'Bow Attack', '', 'Body', 'Body Tune', 'Vel > Bow', 'Drive', '', 'Key Decay'],
 ['Loss', 'Bore Tone', 'Breath', 'Reed Stiff', 'Breath Noise', 'Reed Offset', '', 'Breath Attack', '', 'Body', 'Body Tune', 'Vel > Breath', 'Drive', '', 'Key Decay'],
 ['Decay', 'Tone', 'Hardness', 'Strike Pos', 'Strike Noise', '', 'Mode Ratios', '', '', 'Body', 'Body Tune', 'Vel > Strike', 'Drive', '', 'Key Decay'],
 ['Decay', 'Tone', 'Mallet', 'Strike Pos', 'Stick Noise', '', 'Stiffness', '', 'Snare', 'Shell', 'Shell Tune', 'Vel > Strike', 'Drive', 'Tension', 'Key Decay'],
 ['Decay', 'Tone', 'Hardness', 'Pluck Pos', 'Pluck Noise', 'Saturation', 'Stiffness', '', '', 'Body', 'Body Tune', 'Vel > Excite', 'Drive', 'Tension', 'Key Decay'],
 ['Decay', 'Tone', 'Hardness', 'Pluck Pos', 'Pluck Noise', 'Saturation', 'Stiffness', '', '', 'Body', 'Body Tune', 'Vel > Excite', 'Drive', 'Tension', 'Key Decay'],
 ['Decay', 'Tone', 'Hardness', 'Pluck Pos', 'Pluck Noise', 'Saturation', 'Stiffness', '', '', 'Body', 'Body Tune', 'Vel > Excite', 'Drive', 'Tension', 'Key Decay'],
 ['Loss', 'Bridge Tone', 'Bow Pressure', 'Bow Pos', 'Bow Noise', 'Bow Offset', '', 'Bow Attack', '', 'Body', 'Body Tune', 'Vel > Bow', 'Drive', '', 'Key Decay'],
 ['Loss', 'Bridge Tone', 'Bow Pressure', 'Bow Pos', 'Bow Noise', 'Bow Offset', '', 'Bow Attack', '', 'Body', 'Body Tune', 'Vel > Bow', 'Drive', '', 'Key Decay'],
 ['Loss', 'Bore Tone', 'Breath', 'Reed Stiff', 'Breath Noise', 'Reed Offset', '', 'Breath Attack', '', 'Body', 'Body Tune', 'Vel > Breath', 'Drive', '', 'Key Decay'],
 ['Loss', 'Bore Tone', 'Breath', 'Reed Stiff', 'Breath Noise', 'Reed Offset', '', 'Breath Attack', '', 'Body', 'Body Tune', 'Vel > Breath', 'Drive', '', 'Key Decay'],
 ['Loss', 'Bore Tone', 'Breath', 'Reed Stiff', 'Breath Noise', 'Reed Offset', '', 'Breath Attack', '', 'Body', 'Body Tune', 'Vel > Breath', 'Drive', '', 'Key Decay'],
 ['Decay', 'Bore Tone', 'Breath', '', 'Air Noise', 'Saturation', '', 'Breath Attack', '', 'Body', 'Body Tune', 'Vel > Breath', 'Drive', '', 'Key Decay'],
 ['Decay', 'Tone', 'Mallet', 'Strike Pos', 'Stick Noise', '', 'Stiffness', '', 'Snare', 'Shell', 'Shell Tune', 'Vel > Strike', 'Drive', 'Tension', 'Key Decay'],
 ['Decay', 'Tone', 'Hardness', 'Strike Pos', 'Strike Noise', '', 'Mode Ratios', '', '', 'Body', 'Body Tune', 'Vel > Strike', 'Drive', '', 'Key Decay'],
 ['Decay', 'Tone', 'Hardness', 'Pluck Pos', 'Pluck Noise', 'Saturation', 'Stiffness', '', '', 'Body', 'Body Tune', 'Vel > Excite', 'Drive', 'Tension', 'Key Decay'],
]
def wg_id(o, j): return WG_BASE + WG_STRIDE * o + j
WG_DST_BASE = TER_DST_BASE + TER_STRIDE * OSC_COUNT   # 636
def wgdst(o, j): return WG_DST_BASE + WG_STRIDE * o + j
JP_DST_BASE = WG_DST_BASE + WG_STRIDE * OSC_COUNT   # 732
# JP-8080 source (tools/osc/build_jp.py): parameter j (0..15) of slot o has the id JP_BASE + 16 * o + j and the mod destination 732 + 16 * o + j
JP_BASE = 2300
JP_STRIDE = 16
JP_WAVES = ["Saw", "Square", "Triangle", "Sine", "Noise", "Spectrum", "Super Saw", "Feedback Osc", "Tri Mod"]
JP = [
 (0,  "jpwave",  "JP Waveform",        "Waveform",   0, 8, 6, "", "sel", JP_WAVES),
 (1,  "jppw",    "JP Pulse Width",     "Pulse Width", 0.05, 0.95, 0.5, "", "sld", None),
 (2,  "jppwm",   "JP PWM Depth",       "PWM Depth",  0, 1, 0.0, "", "sld", None),
 (3,  "jppwr",   "JP PWM Rate",        "PWM Rate",   0.05, 20, 1.0, "Hz", "sld", None),
 (4,  "jpdet",   "JP Super Saw Detune", "Detune",    0, 1, 0.4, "", "sld", None),
 (5,  "jpmix",   "JP Super Saw Mix",   "Mix",        0, 1, 0.7, "", "sld", None),
 (6,  "jpwid",   "JP Stereo Width",    "Width",      0, 1, 0.7, "", "sld", None),
 (7,  "jpfb",    "JP Feedback",        "Feedback",   0, 1, 0.5, "", "sld", None),
 (8,  "jpfbc",   "JP Feedback Color",  "Color",      0, 1, 0.3, "", "sld", None),
 (9,  "jptmd",   "JP Tri Mod Depth",   "Mod Depth",  0, 1, 0.5, "", "sld", None),
 (10, "jptmr",   "JP Tri Mod Ratio",   "Mod Ratio",  0, 1, 0.2, "", "sld", None),    # 1 .. 8 (whole numbers)
 (11, "jpstilt", "JP Spectrum Tilt",   "Tilt",       0, 1, 0.5, "", "sld", None),
 (12, "jpspk",   "JP Spectrum Peak",   "Peak",       0, 1, 0.3, "", "sld", None),
 (13, "jpnz",    "JP Noise Mix",       "Noise",      0, 1, 0.0, "", "sld", None),
 (14, "jpdrv",   "JP Drive",           "Drive",      0, 1, 0.0, "", "sld", None),
 (15, "jpsub",   "JP Sub Oscillator",  "Sub",        0, 1, 0.0, "", "sld", None),
]
# labels of parameters 1..15 per waveform ("" = not used)
JP_LABELS = [
 ["", "", "", "", "", "", "", "", "", "", "", "", "Noise", "Drive", "Sub"],
 ["Pulse Width", "PWM Depth", "PWM Rate", "", "", "", "", "", "", "", "", "", "Noise", "Drive", "Sub"],
 ["", "", "", "", "", "", "", "", "", "", "", "", "Noise", "Drive", "Sub"],
 ["", "", "", "", "", "", "", "", "", "", "", "", "Noise", "Drive", "Sub"],
 ["", "", "", "", "", "", "", "", "", "", "", "", "", "Drive", ""],
 ["", "", "", "", "", "", "", "", "", "", "Tilt", "Peak", "Noise", "Drive", "Sub"],
 ["", "", "", "Detune", "Mix", "Width", "", "", "", "", "", "", "Noise", "Drive", "Sub"],
 ["", "", "", "", "", "", "Feedback", "Color", "", "", "", "", "Noise", "Drive", "Sub"],
 ["", "", "", "", "", "", "", "", "Mod Depth", "Mod Ratio", "", "", "Noise", "Drive", "Sub"],
]
def jp_id(o, j): return JP_BASE + JP_STRIDE * o + j
def jpdst(o, j): return JP_DST_BASE + JP_STRIDE * o + j
GR_DST_BASE = JP_DST_BASE + JP_STRIDE * OSC_COUNT   # 828
# Granular source (tools/osc/build_gr.py): parameter j (0..11) of slot o has the id GR_BASE + 16 * o + j and the mod destination 828 + 16 * o + j.  It reads the sample memory of its slot.
GR_BASE = 2400
GR_STRIDE = 16
GR = [
 (0,  "gpos",   "Granular Position",    "Position",   0, 1, 0.3, "", "sld", None),
 (1,  "gsize",  "Granular Grain Size",  "Size",       0, 1, 0.5, "", "sld", None),    # 5 ms .. 500 ms (exponential)
 (2,  "gdens",  "Granular Density",     "Density",    0, 1, 0.5, "", "sld", None),    # 1 .. 200 grains per second (exponential)
 (3,  "gspray", "Granular Spray",       "Spray",      0, 1, 0.1, "", "sld", None),    # random position
 (4,  "gpitch", "Granular Pitch Spread", "Pitch Spread", 0, 1, 0.0, "", "sld", None), # 0 .. 12 semitones
 (5,  "gpan",   "Granular Pan Spread",  "Pan Spread", 0, 1, 0.5, "", "sld", None),
 (6,  "gshape", "Granular Window",      "Window",     0, 1, 0.0, "", "sld", None),    # Hann .. trapezoid
 (7,  "grev",   "Granular Reverse",     "Reverse",    0, 1, 0.0, "", "sld", None),    # probability of a reversed grain
 (8,  "gscan",  "Granular Scan",        "Scan",      -1, 1, 0.0, "", "sld", None),    # the position moves through the sample
 (9,  "gjit",   "Granular Timing",      "Timing Jitter", 0, 1, 0.3, "", "sld", None),
 (10, "gdrive", "Granular Drive",       "Drive",      0, 1, 0.0, "", "sld", None),
 (11, "gvel",   "Granular Velocity",    "Vel > Position", -1, 1, 0.0, "", "sld", None),
]
def gr_id(o, j): return GR_BASE + GR_STRIDE * o + j
def grdst(o, j): return GR_DST_BASE + GR_STRIDE * o + j
AD_DST_BASE = GR_DST_BASE + GR_STRIDE * OSC_COUNT   # 924
# Additive source (tools/osc/build_ad.py): parameter j (0..14) of slot o has the id AD_BASE + 16 * o + j and the mod destination 924 + 16 * o + j
AD_BASE = 2500
AD_STRIDE = 16
AD_SHAPES = ["Saw", "Square", "Triangle", "Organ", "Bell", "Vowel", "Brass", "Hollow"]
AD = [
 (0,  "ashape",  "Additive Spectrum A",   "Spectrum A", 0, 7, 0, "", "sel", AD_SHAPES),
 (1,  "ashapeb", "Additive Spectrum B",   "Spectrum B", 0, 7, 3, "", "sel", AD_SHAPES),
 (2,  "amorph",  "Additive Morph",        "Morph",      0, 1, 0.0, "", "sld", None),
 (3,  "acount",  "Additive Partials",     "Partials",   1, 64, 32, "", "sld", None),
 (4,  "atilt",   "Additive Tilt",         "Tilt",      -1, 1, 0.0, "", "sld", None),
 (5,  "aodd",    "Additive Odd / Even",   "Odd / Even", -1, 1, 0.0, "", "sld", None),
 (6,  "ainh",    "Additive Inharmonicity", "Inharm",     0, 1, 0.0, "", "sld", None),
 (7,  "aform",   "Additive Formant",      "Formant",    0, 1, 0.4, "", "sld", None),
 (8,  "aformg",  "Additive Formant Gain", "Form. Gain", 0, 1, 0.0, "", "sld", None),
 (9,  "ashim",   "Additive Shimmer",      "Shimmer",    0, 1, 0.0, "", "sld", None),
 (10, "ashimr",  "Additive Shimmer Rate", "Shim. Rate", 0.1, 20, 2.0, "Hz", "sld", None),
 (11, "adec",    "Additive Partial Decay", "Partial Decay", 0, 1, 0.0, "", "sld", None),
 (12, "adrive",  "Additive Drive",        "Drive",      0, 1, 0.0, "", "sld", None),
 (13, "awid",    "Additive Stereo Spread", "Width",     0, 1, 0.3, "", "sld", None),
 (14, "avel",    "Additive Velocity",     "Vel > Bright", 0, 1, 0.5, "", "sld", None),
]
def ad_id(o, j): return AD_BASE + AD_STRIDE * o + j
def addst(o, j): return AD_DST_BASE + AD_STRIDE * o + j
DK_DST_BASE = AD_DST_BASE + AD_STRIDE * OSC_COUNT   # 1020
# Modal Drum source (tools/osc/build_dk.py): parameter j (0..15) of slot o has the id DK_BASE + 16 * o + j and the mod destination 1020 + 16 * o + j
DK_BASE = 2600
DK_STRIDE = 16
DK = [
 (0,  "ddecay", "Drum Decay",           "Decay",       0, 1, 0.5, "", "sld", None),    # batter head ring time 0.05 .. 8 s (exponential)
 (1,  "dtone",  "Drum Head Tone",       "Head Tone",   0, 1, 0.6, "", "sld", None),    # coated (dark) .. clear (bright): damping of the upper modes
 (2,  "dhit",   "Drum Hit Position",    "Hit Position", 0, 1, 0.25, "", "sld", None),  # centre .. rim
 (3,  "dstick", "Drum Stick",           "Stick",       0, 1, 0.5, "", "sld", None),    # felt / soft .. hard
 (4,  "dedge",  "Drum Edge",            "Edge",        0, 1, 0.3, "", "sld", None),    # sharp .. round bearing edge
 (5,  "dres",   "Drum Reso Head",       "Reso Head",   0, 1, 0.6, "", "sld", None),
 (6,  "drtune", "Drum Reso Tune",       "Reso Tune",  -1, 1, 0.0, "", "sld", None),    # +-7 semitones against the batter head
 (7,  "dshell", "Drum Shell",           "Shell",       0, 1, 0.4, "", "sld", None),
 (8,  "ddepth", "Drum Shell Depth",     "Shell Depth", 0, 1, 0.5, "", "sld", None),
 (9,  "dsnare", "Drum Snare",           "Snare",       0, 1, 0.0, "", "sld", None),
 (10, "dsten",  "Drum Snare Tension",   "Snare Tension", 0, 1, 0.5, "", "sld", None),
 (11, "dsym",   "Drum Sympathetic",     "Sympathetic", 0, 1, 0.0, "", "sld", None),    # the other Modal Drum slots shake this drum
 (12, "dtens",  "Drum Tension",         "Tension",     0, 1, 0.3, "", "sld", None),    # pitch rises with the vibration energy
 (13, "dvel",   "Drum Velocity",        "Vel > Stick", 0, 1, 0.5, "", "sld", None),
 (14, "ddrive", "Drum Drive",           "Drive",       0, 1, 0.0, "", "sld", None),
 (15, "dsize",  "Drum Size",            "Size",        0, 1, 0.5, "", "sld", None),    # large drums: lower and longer shell
]
def dk_id(o, j): return DK_BASE + DK_STRIDE * o + j
def dkdst(o, j): return DK_DST_BASE + DK_STRIDE * o + j
SP_DST_BASE = DK_DST_BASE + DK_STRIDE * OSC_COUNT   # 1116
# Spectral source (tools/osc/build_sp.py): parameter j (0..15) of slot o has the id SP_BASE + 16 * o + j and the mod destination 1116 + 16 * o + j
SP_BASE = 2700
SP_STRIDE = 16
SP = [
 (0,  "smode",  "Spectral Mode",       "Mode",        0, 1, 0, "", "btn", ["Resynth", "Spectrum"]),   # Resynth: spectral envelope of the sample memory; Spectrum: two formant peaks
 (1,  "spos",   "Spectral Position",   "Position",    0, 1, 0.0, "", "sld", None),   # frame A: where in the sample (Resynth) / formant 1 (Spectrum)
 (2,  "spos2",  "Spectral Position B", "Position B",  0, 1, 0.5, "", "sld", None),
 (3,  "smorph", "Spectral Morph",      "Morph",       0, 1, 0.0, "", "sld", None),   # A -> B
 (4,  "sscan",  "Spectral Scan",       "Scan",       -1, 1, 0.0, "", "sld", None),   # moves both positions through the sample (0 = freeze)
 (5,  "sblur",  "Spectral Blur",       "Blur",        0, 1, 0.3, "", "sld", None),   # smears the spectrum (1/6 octave .. 1.5 octaves)
 (6,  "sshift", "Spectral Shift",      "Shift",      -1, 1, 0.0, "", "sld", None),   # moves the spectral envelope (+-1 octave), the pitch stays
 (7,  "stilt",  "Spectral Tilt",       "Tilt",       -1, 1, 0.0, "", "sld", None),   # dark .. bright
 (8,  "sharm",  "Spectral Harmonics",  "Harmonics",   0, 1, 1.0, "", "sld", None),   # 4 .. 64 partials
 (9,  "sodd",   "Spectral Odd Even",   "Odd / Even", -1, 1, 0.0, "", "sld", None),
 (10, "scomb",  "Spectral Comb",       "Comb",        0, 1, 0.0, "", "sld", None),   # notches every 2nd..8th partial
 (11, "scont",  "Spectral Contrast",   "Contrast",    0, 1, 0.0, "", "sld", None),   # sharpens peaks, removes weak partials
 (12, "sjit",   "Spectral Jitter",     "Jitter",      0, 1, 0.0, "", "sld", None),   # random partial wobble (breath)
 (13, "sspr",   "Spectral Spread",     "Spread",      0, 1, 0.0, "", "sld", None),   # inharmonic stretch
 (14, "swid",   "Spectral Width",      "Width",       0, 1, 0.5, "", "sld", None),
 (15, "svel",   "Spectral Velocity",   "Vel > Pos",   0, 1, 0.0, "", "sld", None),
]
def sp_id(o, j): return SP_BASE + SP_STRIDE * o + j
def spdst(o, j): return SP_DST_BASE + SP_STRIDE * o + j
SF_DST_BASE = SP_DST_BASE + SP_STRIDE * OSC_COUNT   # 1212
# SoundFont source (tools/osc/build_sf.py): parameter j (0..9) of slot o has the id SF_BASE + 16 * o + j and the mod destination 1212 + 16 * o + j.
# The sound memory of the slot (kind SoundFont, endpoint sfBankLoad): 8 floats of preamble + SF_MAX_ZONES * SF_ZF zone records, then the audio (SF_AUDIO samples).
SF_BASE = 2800
SF_STRIDE = 16
SF_MAX_ZONES = 64
SF_ZF = 20          # zone fields: keyLo keyHi velLo velHi start len loopS loopE loopMode root tuneCents sampleRate attenCb pan attackMs holdMs decayMs sustainCb releaseMs scaleTuning
SF_HDR = 8 + SF_MAX_ZONES * SF_ZF     # 1288
SF_AUDIO = 262144
SF_BANK = SF_HDR + SF_AUDIO
SF = [
 (0, "sfgain",  "SoundFont Gain",        "Gain",         -1, 1, 0.0, "", "sld", None),   # +-12 dB
 (1, "sfvel",   "SoundFont Velocity",    "Vel Sens",      0, 1, 0.5, "", "sld", None),
 (2, "sfatk",   "SoundFont Attack",      "Attack",       -1, 1, 0.0, "", "sld", None),   # x0.25 .. x4 of the zone's attack time
 (3, "sfdec",   "SoundFont Decay",       "Decay",        -1, 1, 0.0, "", "sld", None),
 (4, "sfsus",   "SoundFont Sustain",     "Sustain",      -1, 1, 0.0, "", "sld", None),   # +-0.5 on the zone's sustain level
 (5, "sfrel",   "SoundFont Release",     "Release",      -1, 1, 0.0, "", "sld", None),
 (6, "sfloop",  "SoundFont Loop",        "Loop",          0, 2, 0, "", "btn", ["Zone", "Off", "On"]),   # Zone: as in the file; Off: play every sample once; On: loop every zone that has loop points
 (7, "sfpan",   "SoundFont Stereo",      "Stereo",        0, 1, 1.0, "", "sld", None),   # 0 = everything in the centre, 1 = the zones' own pan
 (8, "sfstart", "SoundFont Start",       "Start",         0, 1, 0.0, "", "sld", None),   # start offset inside every zone
 (9, "sfdrive", "SoundFont Drive",       "Drive",         0, 1, 0.0, "", "sld", None),
]
def sf_id(o, j): return SF_BASE + SF_STRIDE * o + j
def sfdst(o, j): return SF_DST_BASE + SF_STRIDE * o + j
BP_DST_BASE = 1488   # after the TZFM / FM / mixer destinations (1308..1487, see MOD_DST in patch/index.js)
# Bagpipe source (tools/osc/build_bp.py, own implementation after the design described in the manual of Quilcom SIM-BP; no code of it): ids BP_BASE + 16 * o + j, mod destination 1488 + 16 * o + j.
BP_BASE = 3500
BP_STRIDE = 16
BP_SCALES = ["Equal", "Just", "Highland"]
BP_REEDS = ["Narrow", "Wide", "Saw Spike", "Sharp Spike", "Half Sine", "Triangle", "Double Pulse", "Buzzy", "Rounded"]
BP_CHORDS = ["Off", "Octaves", "Oct + Fifth", "Fifth", "Minor"]
BP_KEYS = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]
BP = [
 (0,  "bpscale",  "Bagpipe Scale",         "Scale",       0, 2, 2, "", "sel", BP_SCALES),   # tuning of the notes against the drone key
 (1,  "bpreed",   "Bagpipe Reed",          "Reed",        0, 8, 3, "", "sel", BP_REEDS),    # shape of the reed pulse
 (2,  "bpdouble", "Bagpipe Reed Type",     "Reed Type", 0, 1, 0.0, "", "sld", None),    # output from the tap (single reed) ... from the end (double reed)
 (3,  "bpconic",  "Bagpipe Bore Shape",    "Bore Shape", 0, 1, 0.0, "", "sld", None), # all harmonics ... odd harmonics only
 (4,  "bpcoup",   "Bagpipe Coupling",      "Coupling",    0, 1, 0.22, "", "sld", None),    # tap position of the reed in the waveguide
 (5,  "bpbore",   "Bagpipe Bore",          "Bore",        0, 1, 0.5, "", "sld", None),     # feedback
 (6,  "bpfluct",  "Bagpipe Fluctuation",   "Fluct.",      0, 1, 0.18, "", "sld", None),    # random unsteadiness of the pitch and the amplitude
 (7,  "bpair",    "Bagpipe Air",           "Air",         0, 1, 0.05, "", "sld", None),
 (8,  "bpcolmix", "Bagpipe Colour Mix",    "Colour Mix",  0, 1, 0.4, "", "sld", None),     # comb filter with fixed (inharmonic) peaks: the resonances of the pipe
 (9,  "bpcolf",   "Bagpipe Colour Freq",   "Colour Freq", 0, 1, 0.3, "", "sld", None),
 (10, "bpdrone",  "Bagpipe Drone Level",   "Drone Level", 0, 1, 0.5, "", "sld", None),
 (11, "bpchord",  "Bagpipe Drone Chord",   "Drones",      0, 4, 1, "", "sel", BP_CHORDS),
 (12, "bpkey",    "Bagpipe Drone Key",     "Key",         0, 11, 9, "", "sel", BP_KEYS),
 (13, "bpstrike", "Bagpipe Strike-In",     "Strike-In",   0, 1, 0.4, "", "sld", None),     # the drones start flat and drift up to pitch
 (14, "bpvib",    "Bagpipe Vibrato",       "Vibrato",     0, 1, 0.0, "", "sld", None),     # clipped sine flutter: from a lower pitch up to the note
 (15, "bpblow",   "Bagpipe Blow",          "Blow",        0, 1, 0.0, "", "sld", None),     # pitch droop every 4 seconds
]
def bp_id(o, j): return BP_BASE + BP_STRIDE * o + j
def bpdst(o, j): return BP_DST_BASE + BP_STRIDE * o + j
N_DST_TOTAL = BP_DST_BASE + BP_STRIDE * OSC_COUNT   # 1584
# Swarm source (tools/osc/build_sw.py, own design): ids SW_BASE + 16 * o + j.  No mod matrix destinations (dest numbers 1584.. are taken by Warp 3 and the range is already stretched to 5667).
SW_BASE = 4800
SW_STRIDE = 16
SW = [
 (0, "swn",     "Swarm Partials", "Partials", 2, 16, 12, "", "stp", None),     # number of swarm members (the first one is the anchored fundamental)
 (1, "sworder", "Swarm Order",    "Order",    0, 1, 0.7, "", "sld", None),     # pull of every member towards its place in the harmonic series
 (2, "swrep",   "Swarm Repel",    "Repel",    0, 1, 0.3, "", "sld", None),     # neighbours push each other away (inverse square)
 (3, "swwand",  "Swarm Wander",   "Wander",   0, 1, 0.25, "", "sld", None),    # random turbulence that stirs the swarm
 (4, "swspd",   "Swarm Speed",    "Speed",    0, 1, 0.4, "", "sld", None),     # time scale of the movement
 (5, "swspr",   "Swarm Spread",   "Spread",   0, 1, 0.5, "", "sld", None),     # how far a member may leave its place (also the scatter at note on)
 (6, "swtilt",  "Swarm Tilt",     "Tilt",    -1, 1, 0.0, "", "sld", None),     # amplitude slope of the members
 (7, "swstr",   "Swarm Stretch",  "Stretch", -1, 1, 0.0, "", "sld", None),     # the series the swarm is attracted to: compressed ... stretched (piano-like)
 (8, "swshim",  "Swarm Shimmer",  "Shimmer",  0, 1, 0.3, "", "sld", None),     # members get louder while they move
 (9, "swwid",   "Swarm Width",    "Width",    0, 1, 0.6, "", "sld", None),     # fixed stereo position of every member
]
def sw_id(o, j): return SW_BASE + SW_STRIDE * o + j
