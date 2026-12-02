// MIDI FX rack: six slots, each with its own mode and parameters (DSP: tools/mod/build_mfx.py).
// The DSP keeps the state of every slot, but its parameters (3920.. and the pattern / board parameters, the ids of kMfxIds) always address the slot
// that is shown (parameter 7600). The rack keeps a copy of the data of the other slots, swaps it when the slot changes (only what differs is sent),
// saves it in the plugin state ("njo.mfx") and in the presets (key "mfx").
#pragma once
#include <array>
#include <cmath>
#include <map>
#include <set>
#include <vector>
#include "NjoCore.h"
#include "NjoData.h"
#include "NjoMfxIds.h"

namespace njo
{
    class MfxRack
    {
    public:
        static constexpr int SLOTS = 6, SEL = 7600, MASK = 7601, ON = 3920, MODE = 3921;

        explicit MfxRack (Ctx& c) : ctx (c)
        {
            for (int i = 0; i < kMfxIdCount; ++i)
                if (auto* s = findSpec (kMfxIds[i])) { ids.push_back (kMfxIds[i]); inits.push_back ((float) s->init); }
            for (int i = 0; i < kMfxIdCount; ++i) idSet.insert (kMfxIds[i]);
            for (auto& s : sent) s.assign (ids.size(), std::nanf (""));
            sel = juce::jlimit (0, SLOTS - 1, juce::roundToInt (ctx.get (SEL)));
            restore();
        }

        static bool owns (int id) { return id == SEL || ids_contains (id); }

        int selected() const { return sel; }
        int mask (int k) const { return juce::jlimit (0, 63, juce::roundToInt (ctx.get (MASK + k))); }
        void setMask (int k, int m) { ctx.begin (MASK + k); ctx.set (MASK + k, (float) juce::jlimit (0, 63, m)); ctx.end (MASK + k); }
        bool slotOn (int k) const { return k == sel ? ctx.get (ON) > 0.5f : (has[(size_t) k] && value (k, ON) > 0.5f); }
        int  slotMode (int k) const { return k == sel ? juce::roundToInt (ctx.get (MODE)) : (has[(size_t) k] ? juce::roundToInt (value (k, MODE)) : 0); }

        // show slot k: the data of the shown slot is kept, the data of k is sent where the DSP does not have it yet
        void select (int k)
        {
            k = juce::jlimit (0, SLOTS - 1, k);
            if (k == sel) return;
            capture();
            switchTo (k, data[(size_t) k], has[(size_t) k]);
            persist();
        }

        void resetSlot()   // the shown slot back to its defaults
        {
            for (size_t i = 0; i < ids.size(); ++i) ctx.set (ids[i], inits[i]);
            capture(); persist();
        }

        // the other slots (the shown slot lives in the parameters): {"sel": n, "slots": [null | {"id": value, ...} (only what differs from the default)]}
        juce::var toVar()
        {
            capture();
            auto* o = new juce::DynamicObject(); juce::Array<juce::var> sl;
            for (int k = 0; k < SLOTS; ++k)
            {
                if (k == sel || ! has[(size_t) k]) { sl.add (juce::var()); continue; }
                auto* so = new juce::DynamicObject();
                for (size_t i = 0; i < ids.size(); ++i) if (data[(size_t) k][i] != inits[i]) so->setProperty (juce::Identifier (juce::String (ids[i])), data[(size_t) k][i]);
                sl.add (juce::var (so));
            }
            o->setProperty ("sel", sel); o->setProperty ("slots", sl);
            return juce::var (o);
        }

        // a preset: params hold the shown slot (and the selection 7600), v the others; a preset without v has only the first slot
        void load (const std::map<int, double>& params, const juce::var& v, bool force = false)
        {
            int target = 0;
            if (auto it = params.find (SEL); it != params.end() && std::isfinite (it->second)) target = juce::jlimit (0, SLOTS - 1, (int) std::lround (it->second));
            std::array<std::vector<float>, SLOTS> nd; std::array<bool, SLOTS> nh {};
            auto* so = v.getProperty ("slots", {}).getArray();
            for (int k = 0; k < SLOTS; ++k)
            {
                nd[(size_t) k] = inits; nh[(size_t) k] = true;
                if (k == target)
                {
                    for (size_t i = 0; i < ids.size(); ++i)
                        if (auto it = params.find (ids[i]); it != params.end() && std::isfinite (it->second)) nd[(size_t) k][i] = (float) it->second;
                }
                else if (so != nullptr && k < so->size())
                    if ((*so)[k].getDynamicObject() != nullptr)
                        for (size_t i = 0; i < ids.size(); ++i) if ((*so)[k].hasProperty (juce::Identifier (juce::String (ids[i])))) nd[(size_t) k][i] = (float) (double) (*so)[k][juce::Identifier (juce::String (ids[i]))];
            }
            capture();
            if (force) for (auto& sv : sent) sv.assign (ids.size(), std::nanf (""));   // what the DSP holds is unknown (plugin start)
            for (int k = 0; k < SLOTS; ++k) { data[(size_t) k] = nd[(size_t) k]; has[(size_t) k] = nh[(size_t) k]; }
            // the slots that are not shown first, the one that stays shown last
            for (int k = 0; k < SLOTS; ++k) if (k != target) switchTo (k, data[(size_t) k], true);
            switchTo (target, data[(size_t) target], true);
            persist();
        }

    private:
        Ctx& ctx; std::vector<int> ids; std::vector<float> inits; std::set<int> idSet;
        int sel = 0;
        std::array<std::vector<float>, SLOTS> data;   // the last known data of every slot (the shown slot: as of the last capture)
        std::array<std::vector<float>, SLOTS> sent;   // what the DSP slot holds (NaN = unknown)
        std::array<bool, SLOTS> has {};

        static bool ids_contains (int id) { for (int i = 0; i < kMfxIdCount; ++i) if (kMfxIds[i] == id) return true; return false; }
        float value (int k, int id) const { for (size_t i = 0; i < ids.size(); ++i) if (ids[i] == id) return data[(size_t) k].empty() ? 0.0f : data[(size_t) k][i]; return 0.0f; }

        void capture()
        {
            data[(size_t) sel].resize (ids.size());
            for (size_t i = 0; i < ids.size(); ++i) data[(size_t) sel][i] = ctx.get (ids[i]);
            sent[(size_t) sel] = data[(size_t) sel]; has[(size_t) sel] = true;
        }

        void switchTo (int k, std::vector<float> target, bool known)
        {
            if (! known || target.size() != ids.size()) target = inits;
            ctx.set (SEL, (float) k);
            for (size_t i = 0; i < ids.size(); ++i)
            {
                const float sv = sent[(size_t) k][i];
                if (std::isnan (sv) || sv != target[i] || ctx.get (ids[i]) != target[i]) ctx.set (ids[i], target[i]);
            }
            sel = k; data[(size_t) k] = target; sent[(size_t) k] = target; has[(size_t) k] = true;
        }

        void persist()
        {
            auto v = toVar();
            ctx.be.setStored ("njo.mfx", v);
        }

        // plugin start: the stored slots are sent to the DSP (it only knows what the host restored: the parameters of the shown slot)
        void restore()
        {
            auto v = ctx.be.getStored ("njo.mfx");
            auto* so = v.getProperty ("slots", {}).getArray();
            if (so == nullptr) return;
            std::map<int, double> p;
            for (size_t i = 0; i < ids.size(); ++i) p[ids[i]] = ctx.get (ids[i]);
            p[SEL] = sel;
            load (p, v, true);
        }
    };
}
