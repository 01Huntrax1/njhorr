// MIDI FX rack (NjoMfx.h): the UI side keeps the slots; a model of the DSP (one parameter set per slot, parameter 7600 selects the one the
// parameters write into) must hold what the UI intends after switching, loading a preset and restarting the plugin.
//   built like the screenshot harness: the objects of njo_shot (without shot.cpp) + this file, see README (MIDI FX rack)
#include "../NjoCore.h"
#include "../NjoMock.h"
#include "../NjoMfx.h"
#include <cstdio>

static int fails = 0;
#define CHECK(c) do { if (! (c)) { std::printf ("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)

// the DSP as the rack sees it
struct SimBackend : njo::MockBackend
{
    std::map<int, float> dsp[6]; int live = 0; int sends = 0; bool dspFresh = true;
    std::set<int> state;
    SimBackend() { for (int i = 0; i < njo::kMfxIdCount; ++i) state.insert (njo::kMfxIds[i]); reset(); }
    void reset() { for (auto& d : dsp) { d.clear(); for (int id : state) if (auto* s = njo::findSpec (id)) d[id] = (float) s->init; } live = 0; }
    void setParam (int num, float v) override
    {
        ++sends; values[num] = v;
        if (num == 7600) live = (int) std::lround (v);
        else if (state.count (num)) dsp[live][num] = v;
        notifyParam (num, v);
    }
};

int main()
{
    {
        SimBackend be; njo::Ctx c (be); auto& rk = *c.mfx;
        CHECK (rk.selected() == 0);
        c.set (3920, 1.0f); c.set (3921, 7.0f); c.set (5810, 5.0f);   // slot 1: Arp on, Melodic
        CHECK (rk.slotOn (0) && rk.slotMode (0) == 7 && ! rk.slotOn (1));
        rk.select (1);
        CHECK (be.live == 1 && rk.selected() == 1);
        CHECK (c.get (3920) == 0.0f && c.get (3921) == 0.0f && c.get (5810) != 5.0f);   // a new slot starts with the defaults
        CHECK (be.dsp[0][3921] == 7.0f && be.dsp[0][5810] == 5.0f);                      // and slot 1 kept its data in the DSP
        c.set (3920, 1.0f); c.set (3921, 12.0f);                                          // slot 2: Arp on, Plinko
        CHECK (rk.slotOn (0) && rk.slotOn (1) && rk.slotMode (0) == 7 && rk.slotMode (1) == 12);
        rk.select (0);
        CHECK (c.get (3921) == 7.0f && c.get (5810) == 5.0f && be.live == 0);
        CHECK (be.dsp[1][3921] == 12.0f && be.dsp[0][3921] == 7.0f);
        const int before = be.sends; rk.select (1); rk.select (0);
        CHECK (be.sends - before < 40);   // switching sends what differs, not the whole slot

        // preset round trip
        auto v = rk.toVar(); std::map<int, double> params; for (auto& s : njo::allSpecs()) params[s.num] = c.get (s.num);
        c.set (3921, 2.0f); c.set (3920, 0.0f); rk.select (1); c.set (3921, 3.0f); rk.select (0);
        rk.load (params, v);
        CHECK (rk.selected() == 0 && c.get (3921) == 7.0f && c.get (3920) == 1.0f && be.dsp[0][3921] == 7.0f && be.dsp[1][3921] == 12.0f);
        CHECK (rk.slotMode (1) == 12 && rk.slotOn (1));
        // a preset without a rack (old preset, Init): only the first slot, the others are off with the defaults
        std::map<int, double> old; old[3920] = 1; old[3921] = 4;
        rk.load (old, juce::var());
        CHECK (c.get (3921) == 4.0f && be.dsp[0][3921] == 4.0f && be.dsp[1][3920] == 0.0f && be.dsp[1][3921] == 0.0f && ! rk.slotOn (1));
        // the shown slot comes from the preset
        std::map<int, double> p3; p3[7600] = 3; p3[3920] = 1; p3[3921] = 13;
        rk.load (p3, juce::var());
        CHECK (rk.selected() == 3 && be.live == 3 && be.dsp[3][3921] == 13.0f && be.dsp[0][3921] == 0.0f);

        // plugin restart: the host restored the parameters of the shown slot, the DSP starts empty, the stored slots come from njo.mfx
        rk.load (params, v);
        auto stored = be.stored; auto keep = std::map<int, float> (be.values);
        SimBackend be2; be2.stored = stored;
        for (int id : { 3920, 3921, 5810, 7600 }) be2.values[id] = keep[id];   // what the host restores
        be2.dsp[0][3921] = keep[3921]; be2.dsp[0][3920] = keep[3920];           // the parameters of the shown slot reached slot 1 of the DSP
        njo::Ctx c2 (be2);
        CHECK (be2.dsp[0][3921] == 7.0f && be2.dsp[1][3921] == 12.0f && be2.dsp[1][3920] == 1.0f && be2.live == c2.mfx->selected());
    }
    std::printf (fails ? "FAILED\n" : "ALL OK\n");
    return fails ? 1 : 0;
}
