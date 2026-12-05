// LFO formula page: render (frames, morph, normalize, DC), every preset, APPLY into the LFO wavetable, screenshots.   formula_test <shot folder>
#include "../NjoMock.h"
#include "../NjoPages.h"
#include "../NjoLfoTable.h"
#include "../pages/LfoFormulaEditor.h"
#include <cstdio>

static int fails = 0;
#define CHECK(c) do { if (! (c)) { ++fails; std::printf ("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
static void save (juce::Component& c, const juce::File& f) { auto img = c.createComponentSnapshot (c.getLocalBounds(), true, 1.0f); juce::PNGImageFormat png; f.deleteFile(); juce::FileOutputStream out (f); png.writeImageToStream (img, out); }
struct Stage : juce::Component { void paint (juce::Graphics& g) override { g.fillAll (njo::theme::bg); } };
int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    juce::File dir (argc > 1 ? argv[1] : "/tmp/fml"); dir.createDirectory();
    using E = njo::LfoFormulaEditor; const float half[4] = { 0.5f, 0.5f, 0.5f, 0.5f }; std::string err;

    // render
    { auto t = E::render ("sin(t)", 1, half, false, false, err); CHECK (t.size() == 1 && t[0].size() == 256);
      float e = 0; for (int i = 0; i < 256; ++i) e = juce::jmax (e, std::abs (t[0][(size_t) i] - std::sin (6.2831853f * (float) i / 256))); CHECK (e < 1e-5f); }
    { auto t = E::render ("3*sin(t)", 1, half, false, false, err); float pk = 0; for (float v : t[0]) pk = juce::jmax (pk, std::abs (v)); CHECK (pk == 1.0f); }                 // clipped to the LFO range
    { auto t = E::render ("3*sin(t)", 1, half, true, false, err); float pk = 0; for (float v : t[0]) pk = juce::jmax (pk, std::abs (v)); CHECK (std::abs (pk - 1.0f) < 1e-5f); CHECK (std::abs (t[0][64] - 1.0f) < 1e-3f); }
    { auto t = E::render ("0.5+0.3*sin(t)", 1, half, false, true, err); double m = 0; for (float v : t[0]) m += v; CHECK (std::abs (m / 256) < 1e-5); }
    { auto t = E::render ("mix(tri(x),saw(x),m)", 16, half, false, false, err); CHECK (t.size() == 16);
      float d0 = 0, d15 = 0; for (int i = 0; i < 256; ++i) { float x = (float) i / 256; float tri = x < 0.5f ? 4 * x - 1 : 3 - 4 * x, saw = 2 * x - 1; d0 = juce::jmax (d0, std::abs (t[0][(size_t) i] - tri)); d15 = juce::jmax (d15, std::abs (t[15][(size_t) i] - saw)); }
      CHECK (d0 < 1e-5f && d15 < 1e-5f); }
    { auto t = E::render ("sin(t)*(a*2)", 1, (const float[4]) { 1.0f, 0, 0, 0 }, false, false, err); CHECK (std::abs (t[0][64] - 1.0f) < 1e-5f); }           // a = 1 -> 2 sin, clipped to 1
    { auto t = E::render ("sin(", 1, half, false, false, err); CHECK (t.empty() && ! err.empty()); }
    { auto t = E::render ("sin(t)", 99, half, false, false, err); CHECK (t.size() == 16); }
    // normalize keeps the level differences between frames
    { auto t = E::render ("m*sin(t)*4", 3, half, true, false, err); float p0 = 0, p1 = 0, p2 = 0; for (int i = 0; i < 256; ++i) { p0 = juce::jmax (p0, std::abs (t[0][(size_t) i])); p1 = juce::jmax (p1, std::abs (t[1][(size_t) i])); p2 = juce::jmax (p2, std::abs (t[2][(size_t) i])); }
      CHECK (p0 < 1e-5f && std::abs (p2 - 1.0f) < 1e-4f && std::abs (p1 - 0.5f) < 1e-3f); }
    // every preset
    for (auto& p : E::presets())
    {
        auto t = E::render (p.formula, p.frames, half, p.normalize, p.removeDc, err);
        bool good = (int) t.size() == p.frames && err.empty(); float best = 0;
        for (auto& f : t) { double m = 0, v = 0; for (float x : f) { good = good && std::isfinite (x) && std::abs (x) <= 1.0f; m += x; } m /= 256; for (float x : f) v += (x - m) * (x - m); best = juce::jmax (best, (float) std::sqrt (v / 256)); }
        if (! good || best < 0.05f) std::printf ("preset '%s': ok %d  spread %.3f  %s\n", p.name, (int) good, best, err.c_str());
        CHECK (good && best > 0.05f);
    }
    std::printf ("%d presets\n", (int) E::presets().size());

    // the page: APPLY writes the LFO wavetable and switches the LFO to wave Table
    njo::MockBackend be; njo::Ctx ctx (be); ctx.selectedLfo = 2;
    auto pump = [] { juce::MessageManager::getInstance()->runDispatchLoopUntil (50); };
    for (int shotH : { 330, 200 })
    {
        Stage st; st.setBounds (0, 0, 1086, shotH); E ed (ctx); st.addAndMakeVisible (ed); ed.setBounds (0, 0, 1086, shotH); ed.open(); pump();
        ed.setFormula ("exp(-4x)*cos(6t)", 1, false, false); CHECK (ed.apply());
        CHECK (ctx.lfoTables && ctx.lfoTables->count (2) == 1);
        { auto& f = ctx.lfoTables->frame (2, 0); float e = 0; for (int i = 0; i < 256; ++i) e = juce::jmax (e, std::abs (f[(size_t) i] - std::exp (-4.0f * i / 256) * std::cos (6 * 6.2831853f * i / 256))); CHECK (e < 1e-4f); }
        CHECK (juce::roundToInt (ctx.get (njo::lfoWaveParam (2))) == njo::LFO_TABLE);
        save (st, dir.getChildFile ("formula_" + juce::String (shotH) + ".png"));
        ed.setFormula ("sin(t+6m*sin(2t))", 16, false, false); CHECK (ed.apply()); CHECK (ctx.lfoTables->count (2) == 16); pump();
        save (st, dir.getChildFile ("formula_morph_" + juce::String (shotH) + ".png"));
        ed.setFormula ("sin(t", 1, false, false); CHECK (! ed.apply()); CHECK (ctx.lfoTables->count (2) == 16);   // a broken formula changes nothing
        pump(); save (st, dir.getChildFile ("formula_error_" + juce::String (shotH) + ".png"));
    }
    // the strip: FORMULA button next to EDIT TABLE (LFO tab), the page opens over the strip
    { Stage st; st.setBounds (0, 0, 1086, 200); njo::ModEditors me (ctx); st.addAndMakeVisible (me); me.setBounds (0, 0, 1086, 200); me.setView (2); pump(); save (st, dir.getChildFile ("strip_lfo.png")); }
    // the formulas are stored with the plugin state and come back
    { E ed (ctx); ed.open(); ed.setFormula ("cos(t)", 4, true, true); }
    { E ed (ctx); ed.open(); CHECK (be.getStored ("njo.lfoformula").isArray()); CHECK (be.getStored ("njo.lfoformula")[2]["text"].toString() == "cos(t)"); CHECK ((int) be.getStored ("njo.lfoformula")[2]["frames"] == 4); }
    if (! fails) std::printf ("ALL OK\n");
    return fails ? 1 : 0;
}
