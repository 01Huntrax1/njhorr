// Parameter specs and tables of the Njohrr UI (the data part is generated from patch/index.js by tools/nativeui/gen_data.js).
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <map>
#include <vector>

namespace njo
{
    // ---- layout constants (same as the JS UI) ----
    constexpr int OSC_N = 6, OSC_BASE = 1000, OSC_STRIDE = 64, FM_BASE = 1400, FRQ_BASE = 1600, PM_BASE = 1440, PD_BASE = 1480, RM_BASE = 1520, AM_BASE = 1560, TZ_BASE = 2900, MX_BASE = 5300, MOD_SLOTS = 256, MODX_BASE = 4000;   // 256 matrix slots: 1-10 at 307.., 11-20 at 472.., 21-256 at MODX_BASE + 3 * (slot - 20)
    // NJOHRR_FX_ONLY: the effects-only plugin (Njohrr FX): only the FX page, no page rail and no modulation strip, hence a lower window
    // NJOHRR_MODULAR: the third plugin (Njohrr Modular): the synth with a patch page (nodes and cables) in front of the effect rack
    #ifndef NJOHRR_MODULAR
     #define NJOHRR_MODULAR 0
    #endif
    #ifndef NJOHRR_FX_ONLY
     #define NJOHRR_FX_ONLY 0
    #endif
    constexpr int BASE_W = 1180, BASE_H = NJOHRR_FX_ONLY ? 564 : 760;
    constexpr int MAX_SMP = 524288, CHUNK = 256;
    constexpr int MAX_WT = 524288, MAX_WT_FRAMES = 256;   // wavetables: up to 256 frames of 2048 samples (Vital style)
    inline int oscId (int o, int k) { return OSC_BASE + OSC_STRIDE * o + k; }
    inline int fmId (int s, int d) { return FM_BASE + 6 * s + d; }
    inline int pmId (int s, int d) { return PM_BASE + 6 * s + d; }
    inline int pdId (int s, int d) { return PD_BASE + 6 * s + d; }
    inline int rmId (int s, int d) { return RM_BASE + 6 * s + d; }
    inline int amId (int s, int d) { return AM_BASE + 6 * s + d; }
    inline int tzId (int s, int d) { return TZ_BASE + 6 * s + d; }
    inline int mxId (int kind, int s, int d) { return MX_BASE + 36 * kind + 6 * s + d; }   // 0 crossfade, 1 fold, 2 xor, 3 comparator
    inline bool isModSlotParam (int n) { return (n >= 307 && n <= 336) || (n >= 472 && n <= 501) || (n >= MODX_BASE && n < MODX_BASE + 3 * (MOD_SLOTS - 20)); }
    inline int slotBase (int s) { return s < 10 ? 307 + 3 * s : (s < 20 ? 472 + 3 * (s - 10) : MODX_BASE + 3 * (s - 20)); }   // first (source) parameter of a matrix slot
    const std::map<juce::String, int>& oscKeys();
    int oscKey (const char* name);   // OSC_K["wpos"] ...

    struct Spec
    {
        int num;
        juce::String label;
        double min, max, init;
        juce::String unit, kind;           // kind: sld knb btn sel stp
        juce::StringArray labels;
        int big;
        juce::String shortName;            // "" when the JS spec had none (use label)
        std::vector<std::pair<int, juce::String>> groups;   // option group headers for dropdowns: { first option index, title }

        juce::String name() const { return shortName.isNotEmpty() ? shortName : label; }
        bool isLog() const { return unit == "Hz" && min > 0; }
        // envelope / delay times (Attack, Decay, Release, Delay, Hold in ms, range >= 2 s): cubic taper, so the first part of the knob is the short times (1 ms steps)
        bool isTime() const { return unit == "ms" && min >= 0.0 && max >= 2000.0 && (label.endsWith ("Attack") || label.endsWith ("Decay") || label.endsWith ("Release") || label.endsWith ("Delay") || label.endsWith ("Hold")); }
        bool isSquared() const { return min == -4.0 && max == 4.0; }   // the +-400 % amount of a mod matrix slot: fine steps near 0
        double range() const { return max > min ? max - min : 1.0; }
        double toNorm (double v) const;      // 0..1 (log taper for Hz parameters)
        double fromNorm (double n) const;
    };

    const std::vector<Spec>& allSpecs();
    const Spec* findSpec (int num);          // nullptr if unknown

    const juce::StringArray& filterTypes();  const std::vector<std::pair<int, juce::String>>& filterGroups();
    const juce::StringArray& syncDivs();     const juce::StringArray& modWaves();
    const juce::StringArray& modSrc();       const std::vector<std::pair<int, juce::String>>& modSrcGroups();
    const juce::StringArray& modDst();       const std::vector<std::pair<int, juce::String>>& modDstGroups();
    const juce::StringArray& distTypes();    const juce::StringArray& oscOuts();
    const juce::StringArray& uniStyles();    const juce::StringArray& warpModes();
    const juce::StringArray& lfoModes();     const juce::StringArray& srcTypes();
    const juce::StringArray& noteNames();
    // parameter number -> { matrix destination index, default amount } used by drag and drop modulation
    const std::map<int, std::pair<int, float>>& modTarget();

    // ---- FX rack ----
    struct FxParam { juce::String name; struct Fmt { const char* kind; double a, b; int dec; juce::String unit; } fmt; float def; };
    struct FxType  { juce::String name; float mix; juce::StringArray modes; std::vector<std::pair<int, juce::String>> groups; std::vector<FxParam> params; };
    struct FxRack  { juce::String name; int id, ord; };
    const std::vector<FxType>& fxTypes();
    const std::vector<FxRack>& fxRacks();
    // effect categories of the chooser (Add FX page, oscillator racks) and the types that may run per voice in an oscillator rack
    const std::vector<juce::String>& fxCategories();
    int  fxCategoryOf (int type);          // type = 1.. -> category index
    bool fxVoiceType (int type);           // memory-light types of the oscillator FX racks
    const std::vector<std::pair<juce::String, juce::String>>& fxGatePatterns();   // trance gate patterns: name, 16 steps (# open, + 45 %, . closed)
    // FX-SLOTS: 16 slots per rack. Global slot g: 0..29 = slots 1-10 (rack * 10 + k), 30..47 = slots 11-16 (30 + rack * 6 + j); the same numbering as the DSP
    // The oscillator FX racks use the same numbering as extra racks 3..8 (rack 3 + osc, 16 slots): global slots 48 + osc * 16 + slot, ids 8000 + 272 * osc + 16 * slot + k
    // (k 0..9 like the main slots, 10 sync, 11 env sustain, 12 env release), order 8000 + 272 * osc + 256 + pos
    constexpr int kFxPer = 16, kFxMain = 48, kFxTotal = 48 + 6 * 16, kFxRacks = 9;
    constexpr int kOscFxBase = 8000, kOscFxStride = 272;
    inline bool fxIsOsc (int g)      { return g >= kFxMain; }
    inline int fxG (int rk, int sl)  { return rk >= 3 ? kFxMain + (rk - 3) * 16 + sl : (sl < 10 ? rk * 10 + sl : 30 + rk * 6 + (sl - 10)); }
    inline int fxRkOf (int g)        { return g >= kFxMain ? 3 + (g - kFxMain) / 16 : (g < 30 ? g / 10 : (g - 30) / 6); }
    inline int fxSlOf (int g)        { return g >= kFxMain ? (g - kFxMain) % 16 : (g < 30 ? g % 10 : 10 + (g - 30) % 6); }       // slot number inside its rack, 0..15
    inline int fxSlotId (int g)      { return g >= kFxMain ? kOscFxBase + kOscFxStride * ((g - kFxMain) / 16) + 16 * ((g - kFxMain) % 16) : g < 30 ? fxRacks()[(size_t) (g / 10)].id + (g % 10) * 10 : 3200 + (g - 30) * 10; }   // id of the Type parameter (+1 On, +2 Mix, +3 Mode, +4..+9 P1..P6)
    inline int fxOrdId (int rk, int k) { return rk >= 3 ? kOscFxBase + kOscFxStride * (rk - 3) + 256 + k : k < 10 ? fxRacks()[(size_t) rk].ord + k : 3380 + rk * 6 + (k - 10); }   // processing order parameter of position k
    inline int fxWetId (int g, int k) { return 11000 + 4 * g + k; }   // FX-WET: P7..P10 (Low Cut, High Cut, Width, Sat) of slot g, k 0..3
    inline int fxEnvSusId (int g) { return g >= kFxMain ? fxSlotId (g) + 11 : g < 30 ? 3000 + g : 3000 + (g - 30); }                            // Filter effect envelope: Sustain / Release of slot g (Env Amt, Attack, Decay are P4..P6)
    inline int fxEnvRelId (int g) { return g >= kFxMain ? fxSlotId (g) + 12 : g < 30 ? 3030 + g : 3030 + (g - 30); }   // legacy, never shown
    inline int fxSyncId (int g) { return g >= kFxMain ? fxSlotId (g) + 10 : g < 30 ? 940 + g : 3400 + (g - 30); }                               // tempo sync division of slot g (0 = free, 1..18 = SYNC_DIVS)
    struct FxLoc { int rk = 0, sl = 0, off = 0, g = 0, ord = -1; bool valid = false; };   // sl 0..15, g global slot 0..47; ord >= 0: position of a processing order parameter
    FxLoc fxLocate (int num);
    juce::String fxFormatParam (const FxParam::Fmt&, double n);

    struct LfoPoint { float x, y, c; };
    struct LfoPreset { juce::String name; int wave; std::vector<LfoPoint> pts; };   // wave >= 0: built-in shape, else points
    const std::vector<LfoPreset>& lfoPresets();

    constexpr int LFO_DRAWN = 6;
    constexpr int LFO_TABLE = 7;
    inline int lfoWaveParam (int i) { return 247 + 2 * i; }
    inline int lfoRateParam (int i) { return 248 + 2 * i; }
    inline int lfoSyncParam (int i) { return 502 + 2 * i; }
    inline int lfoDivParam (int i) { return 503 + 2 * i; }
    inline int lfoModeParam (int i) { return 882 + 5 * i; }       // +1 delay +2 rise +3 smooth +4 phase
    inline int envParam (int i) { return 267 + 4 * i; }           // +0 attack +1 decay +2 sustain +3 release
    constexpr int ARP_BASE = 3920;   // arpeggiator: +0 On, +1 Mode, +2 Octaves, +3 Sync, +4 Division, +5 Rate, +6 Gate, +7 Latch
    constexpr int SEQ_BASE = 3600;   // sequencer m: steps 0..15, +16 length, +17 rate, +18 sync, +19 division, +20 glide, +21 direction, +22 retrig, +23 bipolar (ids SEQ_BASE + 32 * m + k)
    inline int seqShapeParam (int m, int k) { return 5000 + 16 * m + k; }   // wave shape of step k (0 flat, 1 ramp down, 2 ramp up, 3 triangle, 4 half sine, 5 gate 50 %, 6 gate 25 %, 7 decay)
    inline int seqParam (int m, int k) { return SEQ_BASE + 32 * m + k; }
    inline int frqParam (int i) { return FRQ_BASE + 4 * i; }      // Freq modulator i: +0 rate (ms) +1 transpose (st) +2 retrig +3 loop
    bool modSourceAllowed (int src, int paramNum);                 // Freq modulators (24..33) only reach the cutoff and Frequency knobs
    juce::String srcShort (int n);           // "LFO 3", "ENV 2", "VEL" ...
    juce::Colour srcColour (int n);

    // value -> display text, identical to fmt() of the JS UI. fxTypes: the effect type held by each of the 30 rack slots.
    juce::String formatValue (const Spec&, double v, const int* fxSlotTypes = nullptr);
}
