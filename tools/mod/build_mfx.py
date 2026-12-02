#!/usr/bin/env python3
"""Idempotent (marker MOD-MFX): MIDI FX rack. Six independent MIDI effect slots (every slot has its own mode and its own parameters:
Arp, 303, Euclid, Melodic, Generative, Galton, Bounce, Cellular, Plinko, Hanenbow, Luminaria) and an oscillator mask per slot.

How: the engine of the arpeggiator keeps working on the variables it always had (the "live" slot = the slot the editor shows, parameters
3920.. write into it). The state of all slots is kept in storage arrays; a slot that is not live is swapped in for its tick (every 16
samples) and for the keys, then swapped out again.  The notes of a slot start voices that only sound on the oscillators of the slot's
mask; keys that no active slot takes play on the oscillators no active slot uses (all of them while no slot is on).

Parameters: 7600 MIDI FX Slot (0..5, the slot the editor and parameters 3920.. refer to), 7601..7606 Osc mask of slot 1..6 (bit o = OSC o+1).
Also writes tools/mod/mfx_ids.json: the parameter ids that belong to the state of a slot (the native UI keeps a copy per slot)."""
import json, os, re, sys
ROOT = os.path.join(os.path.dirname(__file__), '..', '..')
P = os.path.join(ROOT, 'patch', 'Eisenpuls_Synth.cmajor'); J = os.path.join(ROOT, 'patch', 'index.js')
src = open(P).read(); js = open(J).read()
if 'MOD-MFX' in src:
    print('already applied'); sys.exit(0)

def rep(old, new, count=1):
    global src
    assert src.count(old) == count, (old[:70], src.count(old))
    src = src.replace(old, new)

# ---- the state of one slot: the declarations of MOD-ARP .. a3Hard
lines = src.split('\n')
a = next(i for i, l in enumerate(lines) if 'MOD-ARP: arpeggiator ----' in l)
b = next(i for i, l in enumerate(lines) if l.strip().startswith('bool        a3Hard'))
VARS = []   # (type, size or None, name)
for l in lines[a:b + 1]:
    t = l.split('//')[0].strip()
    m = re.match(r'(float64|float|int|bool)(\[(\d+)\])?\s+(.*);$', t)
    if not m: continue
    for d in m.group(4).split(','):
        n = d.strip().split('=')[0].strip()
        if n.startswith('seq'): continue
        VARS.append((m.group(1), int(m.group(3)) if m.group(3) else None, n))
names = [n for _, _, n in VARS]
assert 'arpOn' in names and 'a3Hard' in names and 'plkB' in names and len(names) == len(set(names))
off = {'float': 0, 'int': 0, 'float64': 0}
LAY = []
for t, n, nm in VARS:
    st = 'int' if t == 'bool' else t
    LAY.append((t, n, nm, off[st])); off[st] += n or 1
NF, NI, ND = off['float'], off['int'], off['float64']
def swap(direction):
    out = []
    for t, n, nm, o in LAY:
        st = 'int' if t == 'bool' else t
        arr = {'float': 'mfxSF', 'int': 'mfxSI', 'float64': 'mfxSD'}[st]
        base = {'float': 'bf', 'int': 'bi', 'float64': 'bd'}[st]
        if n is None:
            slot = '%s.at (%s + %d)' % (arr, base, o)
            if direction == 'out': out.append('        %s = %s;' % (slot, ('%s ? 1 : 0' % nm) if t == 'bool' else nm))
            else: out.append('        %s = %s;' % (nm, ('%s != 0' % slot) if t == 'bool' else slot))
        else:
            if direction == 'out': out.append('        for (int i = 0; i < %d; ++i) %s.at (%s + %d + i) = %s.at (i);' % (n, arr, base, o, nm))
            else: out.append('        for (int i = 0; i < %d; ++i) %s.at (i) = %s.at (%s + %d + i);' % (n, nm, arr, base, o))
    return '\n'.join(out)

state = '''    // ---------------- MOD-MFX: MIDI FX rack (6 slots, see tools/mod/build_mfx.py) ----------------
    float[%d]   mfxSF;      // the state of the slots (the variables of MOD-ARP .. MOD-HBLM above, one block per slot)
    int[%d]     mfxSI;
    float64[%d] mfxSD;
    int         mfxSel = 0;       // the slot the editor shows; parameters 3920.. write into it
    int         mfxLive = 0;      // the slot whose state is in the variables
    int         mfxSrc = 6;       // the slot that starts / stops notes right now (6 = the keys)
    int         mfxMaskCur = 63;  // oscillators of the notes that start right now
    int         mfxOnBits = 0;    // bit k: slot k is on
    int         mfxTickBits = 0;  // bit k: the slot is not the live one and still has to run (on, or notes to stop)
    int         mfxDiv = 0;
    bool        mfxReady = false;
    int[8]      mfxMaskOff;       // per slot: the oscillators that the slot does not play (0 = all of them)
''' % (NF * 6, NI * 6, ND * 6)
rep('    bool        a3Hard = false;   // this note jumps to its pitch and restarts the oscillators\n',
    '    bool        a3Hard = false;   // this note jumps to its pitch and restarts the oscillators\n' + state)

funcs = '''    // MOD-MFX: swap the state of a slot out of / into the variables
    void mfxOut (int k)
    {
        int bf = k * %d;
        int bi = k * %d;
        int bd = k * %d;
%s
    }

    void mfxIn (int k)
    {
        int bf = k * %d;
        int bi = k * %d;
        int bd = k * %d;
%s
    }

    void mfxEnsure()
    {
        if (mfxReady) return;
        mfxReady = true;
        for (int k = 0; k < 6; ++k) mfxOut (k);   // every slot starts with the defaults (and the parameter values) of the variables
    }

    void mfxLoad (int k)
    {
        if (k == mfxLive) return;
        mfxEnsure();
        mfxOut (mfxLive);
        mfxIn (k);
        mfxLive = k;
    }

    void mfxEnter (int k)
    {
        mfxLoad (k);
        mfxSrc = k;
        mfxMaskCur = 63 & ~mfxMaskOff.at (k);
    }

    void mfxLeave()
    {
        mfxLoad (mfxSel);
        mfxSrc = 6;
        mfxMaskCur = 63;
    }

    void mfxSelect (int k)
    {
        k = clamp (k, 0, 5);
        if (k == mfxSel) return;
        mfxEnsure();
        if (arpOn > 0.5f || arpCur >= 0 || sqCnt > 0 || evCnt > 0) mfxTickBits |= 1 << mfxSel;
        mfxLoad (k);
        mfxSel = k;
        mfxTickBits &= ~(1 << k);
    }

    void mfxSetOn (float v)
    {
        if (v > 0.5f) mfxOnBits |= 1 << mfxSel;
        else          mfxOnBits &= ~(1 << mfxSel);
    }

    int mfxFree()   // the oscillators that no active slot plays: the keys sound on them
    {
        int u = 0;
        for (int k = 0; k < 6; ++k)
            if (((mfxOnBits >> k) & 1) != 0) u |= 63 & ~mfxMaskOff.at (k);
        return 63 & ~u;
    }

    void mfxPos (int v)   // the playhead / board events only of the slot the editor shows
    {
        if (mfxSrc == mfxSel) seqPos <- v;
    }

    void mfxTick (float dt)
    {
        mfxSrc = mfxSel;
        mfxMaskCur = 63 & ~mfxMaskOff.at (mfxSel);
        arpTick (dt);
        mfxSrc = 6;
        mfxMaskCur = 63;
        mfxDiv++;

        if (mfxDiv >= 16)
        {
            mfxDiv = 0;

            if (mfxTickBits != 0)
            {
                for (int k = 0; k < 6; ++k)
                    if (((mfxTickBits >> k) & 1) != 0 && k != mfxSel)
                    {
                        mfxEnter (k);
                        arpTick (dt * 16.0f);
                        if (arpOn < 0.5f && arpCur < 0 && sqCnt == 0 && evCnt == 0)
                            mfxTickBits &= ~(1 << k);
                    }

                mfxLeave();
            }
        }
    }

''' % (NF, NI, ND, swap('out'), NF, NI, ND, swap('in'))
rep('    // MOD-ARP: the voice start / release code of the MIDI handler, shared by the keys and the arpeggiator\n',
    funcs + '    // MOD-ARP: the voice start / release code of the MIDI handler, shared by the keys and the arpeggiator\n')

# ---- voices
rep('        int     noteNumber;\n        int     stage;        // amp envelope: 0 off, 1 attack, 2 decay/sustain, 3 release\n',
    '        int     noteNumber;\n        int     omask;        // MOD-MFX: oscillators that sound (bit o = OSC o+1)\n        int     osrc;         // MOD-MFX: the MIDI FX slot that started the note (6 = keys)\n        int     stage;        // amp envelope: 0 off, 1 attack, 2 decay/sustain, 3 release\n')
rep('            if (voices.at (dv).active && voices.at (dv).noteNumber == nn && voices.at (dv).stage != 3)\n                return;\n',
    '            if (voices.at (dv).active && voices.at (dv).noteNumber == nn && voices.at (dv).stage != 3 && voices.at (dv).osrc == mfxSrc)   // MOD-MFX\n                return;\n')
rep('bool  monoMode = voiceMode > 0.5f || (arpOn > 0.5f && int (arpMode + 0.5f) == 5);', 'bool  monoMode = voiceMode > 0.5f || (mfxSrc < 6 && arpOn > 0.5f && int (arpMode + 0.5f) == 5);')
rep('        voices.at (v).noteNumber = nn;\n        voices.at (v).targetFreq = target;\n',
    '        voices.at (v).noteNumber = nn;\n        voices.at (v).omask = mfxMaskCur;   // MOD-MFX\n        voices.at (v).osrc = mfxSrc;\n        voices.at (v).targetFreq = target;\n')
rep('            if (voices.at (i).active && voices.at (i).noteNumber == nn)\n            {\n                voices.at (i).stage = 3;\n',
    '            if (voices.at (i).active && voices.at (i).noteNumber == nn && voices.at (i).osrc == mfxSrc)   // MOD-MFX\n            {\n                voices.at (i).stage = 3;\n')
rep('                if (arpOn > 0.5f && int (arpMode + 0.5f) == 5)   // MOD-ARP303: a slide is at least 60 ms',
    '                if (voices.at (i).osrc == mfxSel && arpOn > 0.5f && int (arpMode + 0.5f) == 5)   // MOD-ARP303: a slide is at least 60 ms')
# render: a masked oscillator still runs (FM / modulation source) but does not reach the mix
rep('                    if (lvl <= 0.0005f && ! fmUsed.at (o) && (vmodSrc & (1 << o)) == 0)   // MATFAST',
    '                    bool omuted = ((voices.at (i).omask >> o) & 1) == 0;   // MOD-MFX\n\n                    if ((lvl <= 0.0005f || omuted) && ! fmUsed.at (o) && (vmodSrc & (1 << o)) == 0)   // MATFAST')
rep('                    if (lvl <= 0.0005f)\n                        continue;\n\n                    // ----- level, pan, output route -----',
    '                    if (lvl <= 0.0005f || omuted)\n                        continue;\n\n                    // ----- level, pan, output route -----')
# viz events of the engine only for the slot the editor shows
za = src.index('    void arpPress (int nn, float vel)')
zb = src.index('    event midiIn (std::midi::Message msg)')
seg = src[za:zb]
seg, n = re.subn(r'seqPos <- (.*);', r'mfxPos (\1);', seg)
assert n >= 8, n
src = src[:za] + seg + src[zb:]

# ---- MIDI handler
oldm = src[src.index('    event midiIn (std::midi::Message msg)'):src.index('    // INSPIRATOR-DSP: engine (tools/mod/inspirator_source.cmajor.txt)')]
newm = '''    event midiIn (std::midi::Message msg)
    {
        if (insOn > 0.5f && ins_midi (msg))   // INSPIRATOR-DSP
            return;

        if (msg.isNoteOn())
        {
            int   nn  = msg.getNoteNumber();
            float vel = msg.getFloatVelocity();

            if (mfxOnBits != 0)   // MOD-MFX: the active slots
            {
                for (int k = 0; k < 6; ++k)
                    if (((mfxOnBits >> k) & 1) != 0)
                    {
                        mfxEnter (k);
                        arpPress (nn, vel);
                    }

                mfxLeave();
            }

            int fr = mfxFree();   // the keys play the oscillators no slot uses

            if (fr != 0)
            {
                mfxSrc = 6;
                mfxMaskCur = fr;
                voiceNoteOn (nn, vel);
                mfxMaskCur = 63;
            }
        }
        else if (msg.isNoteOff())
        {
            int nn = msg.getNoteNumber();

            if (mfxOnBits != 0)
            {
                for (int k = 0; k < 6; ++k)
                    if (((mfxOnBits >> k) & 1) != 0)
                    {
                        mfxEnter (k);
                        arpRelease (nn);

                        if (arpCur != nn && ! sqHas (nn))   // MOD-SQM: a sequencer note with the same number keeps sounding
                            voiceNoteOff (nn);
                    }

                mfxLeave();
            }

            mfxSrc = 6;
            voiceNoteOff (nn);
        }
    }

'''
src = src.replace(oldm, newm)
rep('            wtBuildTick();\n            arpTick (dt);   // MOD-ARP\n', '            wtBuildTick();\n            mfxTick (dt);   // MOD-ARP / MOD-MFX\n')

# ---- parameters
decl = ['    input event float param7600 [[ name: "MIDI FX Slot", min: 0.0, max: 5.0, init: 0.0, step: 1.0, automatable: false ]];   // MOD-MFX']
for k in range(6):
    decl.append('    input event float param%d [[ name: "MIDI FX %d Oscillators", min: 0.0, max: 63.0, init: 63.0, step: 1.0, automatable: false ]];   // MOD-MFX' % (7601 + k, k + 1))
rep('    input event float param3927 [[ name: "Arp Latch", min: 0.0, max: 1.0, init: 0.0, step: 1.0 ]];   // MOD-ARP\n',
    '    input event float param3927 [[ name: "Arp Latch", min: 0.0, max: 1.0, init: 0.0, step: 1.0 ]];   // MOD-ARP\n' + '\n'.join(decl) + '\n')
ev = ['    event param7600 (float v) { mfxSelect (int (v + 0.5f)); }   // MOD-MFX']
for k in range(6):
    ev.append('    event param%d (float v) { mfxMaskOff.at (%d) = 63 & ~int (v + 0.5f); }   // MOD-MFX' % (7601 + k, k))
rep('    event param3920 (float v) { arpOn = v; }   // MOD-ARP\n', '    event param3920 (float v) { arpOn = v; mfxSetOn (v); }   // MOD-ARP\n')
rep('    event param3927 (float v) { arpLatch = v; }   // MOD-ARP\n', '    event param3927 (float v) { arpLatch = v; }   // MOD-ARP\n' + '\n'.join(ev) + '\n')
open(P, 'w').write(src)

# ---- the ids that belong to the state of a slot
rx = re.compile(r'\b(' + '|'.join(names) + r')\b')
L = src.split('\n'); ids = []
for i, l in enumerate(L):
    m = re.match(r'^    event param(\d+) \(float v\)(.*)$', l)
    if not m: continue
    body = m.group(2); j = i
    while body.count('{') != body.count('}'):
        j += 1; body += L[j]
    if rx.search(body) and not (7600 <= int(m.group(1)) <= 7606): ids.append(int(m.group(1)))
json.dump(sorted(ids), open(os.path.join(os.path.dirname(__file__), 'mfx_ids.json'), 'w'))
print('slot state: %d floats, %d ints, %d float64; %d parameters' % (NF, NI, ND, len(ids)))

# ---- index.js specs
specs = '''    // MOD-MFX: MIDI FX rack: slot shown by the editor (7600) and the oscillator mask of every slot (7601..7606)
    L.push([7600, "MIDI FX Slot", 0, 5, 0, "", "stp", null, 1, "Slot"]);
    for (let i = 0; i < 6; i++) L.push([7601 + i, "MIDI FX " + (i + 1) + " Oscillators", 0, 63, 63, "", "stp", null, 1, "Oscillators"]);
'''
anchor = '    L.push([3928, "Seq Monitor (editor: 0 = none, 1-10 = sequencer shown)"'
assert js.count(anchor) == 1
js = js.replace(anchor, specs + anchor)
open(J, 'w').write(js)
print('applied')
