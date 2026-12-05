// Table vault (LFO / Wavefilter / Shaper / Filter Table): files, folders, round trip through the importers, button layout.  tablevault_test <out folder>
#include "../NjoMock.h"
#include "../NjoPages.h"
#include "../NjoLfoTable.h"
#include "../NjoMemory.h"
#include "../NjoTableVault.h"
#include "../pages/Editors.h"
#include <cstdio>

static int fails = 0;
#define CHECK(c) do { if (! (c)) { ++fails; std::printf ("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
static void save (juce::Component& c, const juce::File& f) { auto img = c.createComponentSnapshot (c.getLocalBounds(), true, 1.0f); juce::PNGImageFormat png; f.deleteFile(); juce::FileOutputStream out (f); png.writeImageToStream (img, out); }
struct Stage : juce::Component { void paint (juce::Graphics& g) override { g.fillAll (njo::theme::bg); } };

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    juce::File out (argc > 1 ? argv[1] : "/tmp/tv"); out.createDirectory();
    juce::File root = out.getChildFile ("root"); root.deleteRecursively(); root.createDirectory();
    njo::MockBackend be; njo::Ctx ctx (be);
    auto pump = [] { juce::MessageManager::getInstance()->runDispatchLoopUntil (60); };

    // LFO: table -> wav -> table
    njo::LfoTables T (ctx);
    for (int i = 0; i < 256; ++i) { T.setCount (0, 3); for (int k = 0; k < 3; ++k) T.frame (0, k)[(size_t) i] = std::sin (6.2831853f * (float) i / 256 * (k + 1)); }
    T.commitAll (0);
    std::vector<float> data; for (int k = 0; k < 3; ++k) { auto& fr = T.frame (0, k); data.insert (data.end(), fr.begin(), fr.end()); }
    int loaded = 0;
    njo::tablevault::Hooks h; h.current = [&] { return njo::tablevault::expandFrames (data, 256, 2048, true); };
    h.load = [&] (const juce::File& f) { juce::String m; ++loaded; return T.importFile (1, f, m); };
    auto src = njo::tablevault::makeSource (root, "LFO", "LFO table vault", "vault-LFO", h);
    CHECK (root.getChildFile ("Tables/LFO").isDirectory());
    CHECK (src.list().empty());
    src.saveAs ("Triple", ""); src.saveAs ("Deep one", "Bass/Sub");
    auto L = src.list(); CHECK (L.size() == 2);
    CHECK (L[0].group == "" && L[0].name == "Triple"); CHECK (L[1].group == "Bass/Sub" && L[1].id == "Bass/Sub/Deep one.wav");
    auto fo = src.folders(); CHECK (fo.size() == 2 && fo[0] == "Bass" && fo[1] == "Bass/Sub");
    CHECK (src.apply (L[0])); CHECK (loaded == 1 && T.count (1) == 3);
    float err = 0; for (int k = 0; k < 3; ++k) for (int i = 0; i < 256; ++i) err = juce::jmax (err, std::abs (T.frame (1, k)[(size_t) i] - T.frame (0, k)[(size_t) i]));
    std::printf ("round trip error %.5f\n", err); CHECK (err < 0.06f);
    CHECK (src.rename (L[0], "Renamed")); CHECK (src.list()[0].name == "Renamed" || src.list()[1].name == "Renamed");
    L = src.list();
    for (auto& it : L) if (it.name == "Renamed") { CHECK (src.move (it, "Bass")); }
    CHECK (root.getChildFile ("Tables/LFO/Bass/Renamed.wav").existsAsFile());
    CHECK (! src.move (L[0], "../x"));
    L = src.list(); for (auto& it : L) if (it.name == "Deep one") CHECK (src.remove (it));
    CHECK (src.list().size() == 1);
    // a path out of the vault is refused by saveAs
    src.saveAs ("Evil", "../.."); CHECK (! root.getChildFile ("Evil.wav").existsAsFile() && src.list().size() == 1);

    // table editors: curve file -> SoundMemory (Wavefilter, Shaper, Filter Table)
    njo::SoundMemory mem (ctx);
    std::vector<float> tb (4 * 512); for (size_t i = 0; i < tb.size(); ++i) tb[i] = std::sin (6.2831853f * (float) (i % 512) / 512 * (float) (1 + i / 512)) * 0.8f;
    auto wf = root.getChildFile ("Tables/Wavefilter/curves.wav"); CHECK (njo::tablevault::writeWav (wf, njo::tablevault::expandFrames (tb, 512, 4096, false)));
    bool done = false, ok = false; mem.load (njo::SoundMemory::FilterTable, 0, wf, [&] (bool o, const juce::String&) { ok = o; done = true; });
    for (int i = 0; i < 100 && ! done; ++i) pump();
    CHECK (ok); auto* s = mem.get (njo::SoundMemory::FilterTable, 0); CHECK (s && s->data.size() == 4 * 512);
    if (s && s->data.size() == 4 * 512) { float pk = 0, pt = 0; for (size_t i = 0; i < tb.size(); ++i) { pk = juce::jmax (pk, std::abs (s->data[i])); pt = juce::jmax (pt, std::abs (tb[i])); }   // the loader normalises the peak
      float e = 0; for (size_t i = 0; i < tb.size(); ++i) e = juce::jmax (e, std::abs (s->data[i] / pk - tb[i] / pt)); std::printf ("curve round trip error %.5f\n", e); CHECK (e < 0.02f); }
    done = false; mem.load (njo::SoundMemory::ShaperTable, 1, wf, [&] (bool o, const juce::String&) { ok = o; done = true; });
    for (int i = 0; i < 100 && ! done; ++i) pump();
    CHECK (ok && mem.get (njo::SoundMemory::ShaperTable, 1) != nullptr);

    // layout: the VAULT button sits in the toolbar of the editor and of the LFO strip
    { Stage st; st.setBounds (0, 0, 1086, 438); njo::TableEditor ed (ctx, mem, 0, true); st.addAndMakeVisible (ed); ed.setBounds (0, 0, 1086, 438); ed.open(); pump(); save (st, out.getChildFile ("table_editor.png")); }
    { Stage st; st.setBounds (0, 0, 1086, 438); njo::ModEditors me (ctx); st.addAndMakeVisible (me); me.setBounds (0, 0, 1086, 438); me.setView (2); pump(); save (st, out.getChildFile ("lfo.png")); }
    std::printf (fails ? "%d FAILURES\n" : "ALL OK\n", fails);
    return fails ? 1 : 0;
}
