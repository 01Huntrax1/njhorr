#include "LfoFormulaEditor.h"
#include "../NjoExpr.h"
#include "../NjoLfoTable.h"
#include "../NjoLfo2.h"
#include <cmath>

namespace njo
{
    using namespace theme;

    namespace
    {
        constexpr int P = LfoTables::points, F = LfoTables::maxFrames;
        struct Saved { std::string text = "sin(t)"; float p[4] = { 0.5f, 0.5f, 0.5f, 0.5f }; int frames = 1; bool norm = false, dc = false; };
    }

    const std::vector<LfoFormulaEditor::Preset>& LfoFormulaEditor::presets()
    {
        static const std::vector<Preset> v = {
            { "Sine", "sin(t)", 1, false, false },
            { "Two harmonics", "sin(t)+sin(3t)/3", 1, true, false },
            { "Odd series (square-ish)", "sin(t)+sin(3t)/3+sin(5t)/5+sin(7t)/7+sin(9t)/9", 1, true, false },
            { "Damped ring", "exp(-4x)*cos(6t)", 1, false, false },
            { "Gauss pulse (a = width)", "2*exp(-((x-0.5)*(6+14a))^2)-1", 1, false, false },
            { "Heartbeat", "exp(-((x-0.2)*30)^2)+0.6*exp(-((x-0.38)*22)^2)", 1, true, true },
            { "Bounce", "abs(sin(pi*x*(2+6x)))*2-1", 1, false, false },
            { "Stairs (8 steps)", "floor(x*8)/7*2-1", 1, false, false },
            { "Random steps", "noise(x*8)", 1, false, false },
            { "S curve (a = steepness)", "tanh((x-0.5)*(4+16a))", 1, true, false },
            { "Chebyshev T3", "4*sin(t)^3-3*sin(t)", 1, false, false },
            { "Beating sines (a = detune)", "sin(t)*sin(t*(8+4a))", 1, true, false },
            { "Rose", "cos(5t)*sin(t)", 1, true, false },
            { "Spring", "sin(t)*(1-x)+0.5*sin(9t)*x", 1, true, false },
            { "Wavefolder morph", "sin(pi*(0.5+3m)*sin(t))", 16, false, false },
            { "FM morph", "sin(t+6m*sin(2t))", 16, false, false },
            { "Pulse width morph", "if(x<0.1+0.8m,1,-1)", 16, false, true },
            { "Triangle to saw", "mix(tri(x),saw(x),m)", 16, false, false },
            { "Lissajous morph", "sin(3t+pi*m)*cos(2t)", 16, true, false },
            { "Harmonics grow", "sin(t)+m*sin(2t)+m*m*sin(3t)", 8, true, false },
            { "Exponential ramp (a = curve)", "(exp(x*(1+8a))-1)/(exp(1+8a)-1)*2-1", 1, false, false },
            { "Parabola", "1-8*(x-0.5)^2", 1, false, false },
        };
        return v;
    }

    std::vector<std::vector<float>> LfoFormulaEditor::render (const std::string& formula, int frames, const float params[4], bool normalize, bool removeDc, std::string& error)
    {
        Expr e; std::vector<std::vector<float>> out;
        if (! e.compile (formula, error)) return out;
        frames = juce::jlimit (1, F, frames);
        for (int f = 0; f < frames; ++f)
        {
            const double m = frames > 1 ? (double) f / (double) (frames - 1) : 0.0;
            std::vector<float> d ((size_t) P); double mean = 0;
            for (int i = 0; i < P; ++i) { d[(size_t) i] = (float) e.eval ((double) i / (double) P, m, params[0], params[1], params[2], params[3]); mean += d[(size_t) i]; }
            if (removeDc) { mean /= P; for (auto& v : d) v -= (float) mean; }
            out.push_back (std::move (d));
        }
        float peak = 0; for (auto& d : out) for (float v : d) peak = juce::jmax (peak, std::abs (v));
        const float k = normalize && peak > 1e-6f ? 1.0f / peak : 1.0f;      // one scale for all frames, so the morph keeps its relative levels
        for (auto& d : out) for (auto& v : d) v = juce::jlimit (-1.0f, 1.0f, v * k);
        return out;
    }

    struct LfoFormulaEditor::Impl
    {
        Ctx& ctx; LfoFormulaEditor& owner;
        mutable Saved st[10]; Expr expr; std::string err; bool ok = false;
        int sel = 0;                       // frame shown (m = sel / (frames - 1))
        int hoverX = -1; int drag = -1;    // drag: parameter bar being dragged
        juce::TextEditor ed;
        juce::Rectangle<int> plot, chipRow, status;
        enum Kind { Bar, Frames, Toggle, Button };
        struct Tile { Kind kind; juce::String text; int idx; juce::Rectangle<int> r; std::function<void()> fn; };
        std::vector<Tile> tiles;
        bool applied = false;

        Impl (Ctx& c, LfoFormulaEditor& o) : ctx (c), owner (o) {}
        int lfo() const { return juce::jlimit (0, 9, ctx.selectedLfo); }
        Saved& S() const { return st[lfo()]; }
        LfoTables& T() { if (! ctx.lfoTables) ctx.lfoTables = std::make_shared<LfoTables> (ctx); return *ctx.lfoTables; }

        void load()
        {
            auto v = ctx.be.getStored ("njo.lfoformula");
            for (int l = 0; l < 10; ++l)
            {
                auto o = v.isArray() ? v[l] : juce::var();
                if (! o.isObject()) continue;
                Saved s; auto t = o["text"].toString().toStdString(); if (t.size() > 0 && t.size() < 500) s.text = t;
                for (int k = 0; k < 4; ++k) s.p[k] = juce::jlimit (0.0f, 1.0f, (float) (double) o["p"][k]);
                s.frames = juce::jlimit (1, F, (int) o["frames"]); s.norm = (bool) o["norm"]; s.dc = (bool) o["dc"]; st[l] = s;
            }
        }
        void store()
        {
            juce::Array<juce::var> a;
            for (int l = 0; l < 10; ++l)
            {
                auto* o = new juce::DynamicObject(); auto& s = st[l];
                o->setProperty ("text", juce::String (s.text)); juce::Array<juce::var> p; for (float x : s.p) p.add ((double) x);
                o->setProperty ("p", juce::var (p)); o->setProperty ("frames", s.frames); o->setProperty ("norm", s.norm); o->setProperty ("dc", s.dc); a.add (juce::var (o));
            }
            ctx.be.setStored ("njo.lfoformula", juce::var (a));
        }
        void recompile() { S().text = ed.getText().toStdString(); ok = expr.compile (S().text, err); sel = juce::jlimit (0, S().frames - 1, sel); owner.repaint(); }
        void syncEditor() { ed.setText (juce::String (S().text), false); recompile(); owner.resized(); }

        void applyNow()
        {
            if (! ok) { ctx.status ("formula error: " + juce::String (err)); return; }
            std::string e2; auto tab = render (S().text, S().frames, S().p, S().norm, S().dc, e2);
            if (tab.empty()) return;
            auto& t = T(); const int l = lfo();
            t.setCount (l, (int) tab.size());
            for (size_t f = 0; f < tab.size(); ++f) t.frame (l, (int) f) = tab[f];
            t.commitAll (l);
            const int wp = lfoWaveParam (l);
            ctx.begin (wp); ctx.set (wp, (float) LFO_TABLE); ctx.end (wp);
            store(); applied = true;
            ctx.status ("LFO " + juce::String (l + 1) + ": formula applied" + (tab.size() > 1 ? " (" + juce::String ((int) tab.size()) + " frames, scan them with the LFO position knob)" : juce::String()));
            owner.repaint();
        }

        void presetMenu()
        {
            juce::PopupMenu m; int id = 1;
            for (auto& p : presets()) m.addItem (id++, juce::String (p.name) + (p.frames > 1 ? "  (morph)" : ""));
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&owner), [this, sp = juce::Component::SafePointer<LfoFormulaEditor> (&owner)] (int r)
            {
                if (sp == nullptr || r <= 0) return;
                auto& p = presets()[(size_t) r - 1]; auto& s = S();
                s.text = p.formula; s.frames = p.frames; s.norm = p.normalize; s.dc = p.removeDc; for (auto& x : s.p) x = 0.5f; sel = 0;
                syncEditor(); store();
            });
        }

        void buildTiles()
        {
            tiles.clear(); const char* nm[4] = { "a", "b", "c", "d" };
            for (int k = 0; k < 4; ++k) tiles.push_back ({ Bar, nm[k], k, {}, {} });
            tiles.push_back ({ Frames, "FRAMES", 0, {}, {} });
            tiles.push_back ({ Toggle, "NORMALIZE", 0, {}, [this] { S().norm = ! S().norm; store(); } });
            tiles.push_back ({ Toggle, "REMOVE DC", 1, {}, [this] { S().dc = ! S().dc; store(); } });
            tiles.push_back ({ Button, "PRESETS", 0, {}, [this] { presetMenu(); } });
            tiles.push_back ({ Button, "APPLY", 0, {}, [this] { applyNow(); } });
            tiles.push_back ({ Button, "CLOSE", 0, {}, [this] { store(); owner.setVisible (false); if (owner.onClose) owner.onClose(); } });
        }

        // coordinate system
        float px (double x) const { return (float) plot.getX() + (float) x * (float) plot.getWidth(); }
        static constexpr float yMax = 1.3f;
        float py (double y) const { return (float) plot.getCentreY() - (float) y / yMax * (float) plot.getHeight() * 0.5f; }
        double mval() const { return S().frames > 1 ? (double) sel / (double) (S().frames - 1) : 0.0; }
    };

    LfoFormulaEditor::LfoFormulaEditor (Ctx& c) : impl (new Impl (c, *this))
    {
        auto& I = *impl; I.load(); I.buildTiles();
        I.ed.setMultiLine (false); I.ed.setFont (mono (15.0f)); I.ed.setTextToShowWhenEmpty ("formula, e.g. sin(t)+sin(3t)/3", dim);
        I.ed.setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff0b0404)); I.ed.setColour (juce::TextEditor::textColourId, ink);
        I.ed.setColour (juce::TextEditor::outlineColourId, line); I.ed.setColour (juce::TextEditor::focusedOutlineColourId, red); I.ed.setColour (juce::CaretComponent::caretColourId, red);
        I.ed.setSelectAllWhenFocused (false); I.ed.setInputRestrictions (300);
        I.ed.onTextChange = [this] { impl->recompile(); };
        I.ed.onReturnKey = [this] { impl->recompile(); impl->applyNow(); };
        I.ed.onEscapeKey = [this] { impl->store(); setVisible (false); if (onClose) onClose(); };
        addAndMakeVisible (I.ed); setVisible (false);
    }
    LfoFormulaEditor::~LfoFormulaEditor() = default;
    void LfoFormulaEditor::setFormula (const juce::String& text, int frames, bool normalize, bool removeDc)
    {
        auto& s = impl->S(); s.frames = juce::jlimit (1, F, frames); s.norm = normalize; s.dc = removeDc; s.text = text.toStdString(); impl->sel = 0; impl->syncEditor(); impl->store();
    }
    bool LfoFormulaEditor::apply() { impl->applied = false; impl->applyNow(); return impl->applied; }
    void LfoFormulaEditor::open() { impl->applied = false; impl->sel = 0; impl->syncEditor(); setVisible (true); toFront (true); resized(); repaint(); impl->ed.grabKeyboardFocus(); }

    void LfoFormulaEditor::resized()
    {
        auto& I = *impl; auto b = getLocalBounds().reduced (12, 8);
        b.removeFromTop (16);
        I.ed.setBounds (b.removeFromTop (26)); b.removeFromTop (3);
        I.status = b.removeFromTop (13); b.removeFromTop (3);
        const int tw = 104, th = 20, nT = (int) I.tiles.size();
        const int rows = juce::jmax (1, (b.getHeight() + 4) / (th + 4));
        const int cols = (nT + rows - 1) / rows;
        auto side = b.removeFromRight (cols * (tw + 4) - 4); b.removeFromRight (10);
        for (int k = 0; k < nT; ++k) I.tiles[(size_t) k].r = { side.getX() + (k / rows) * (tw + 4), side.getY() + (k % rows) * (th + 4), tw, th };
        const bool chips = I.S().frames > 1;
        I.chipRow = chips && b.getHeight() > 90 ? b.removeFromTop (18) : juce::Rectangle<int>();
        if (! I.chipRow.isEmpty()) b.removeFromTop (3);
        I.plot = b.withTrimmedLeft (34).withTrimmedBottom (15).withTrimmedTop (4).withTrimmedRight (4);
    }

    void LfoFormulaEditor::paint (juce::Graphics& g)
    {
        auto& I = *impl; auto& s = I.S();
        paintCard (g, getLocalBounds().toFloat());
        g.setColour (red); g.setFont (impact (11.0f));
        g.drawText ("LFO " + juce::String (I.lfo() + 1) + " FORMULA", 14, 6, 300, 16, juce::Justification::centredLeft);
        g.setColour (dim); g.setFont (font (9.0f));
        g.drawText ("x = cycle 0..1   t = 2 pi x   m = morph over the frames   a b c d = the four bars", 150, 6, getWidth() - 164, 16, juce::Justification::centredRight);
        // status line
        g.setFont (font (10.0f, true));
        if (I.ok) { g.setColour (juce::Colour (0xff7be07a)); g.drawText (juce::String::fromUTF8 ("\xE2\x9C\x93 ") + "ok - Enter or APPLY writes it into the LFO wavetable" + (I.applied ? "  (applied)" : ""), I.status, juce::Justification::centredLeft); }
        else { g.setColour (juce::Colour (0xffff594e)); g.drawText (juce::String (I.err), I.status, juce::Justification::centredLeft); }

        // frame chips
        if (! I.chipRow.isEmpty())
        {
            const int cw = juce::jmin (34, (I.chipRow.getWidth() - 4 * 15) / F);
            for (int f = 0; f < s.frames; ++f)
            {
                auto r = juce::Rectangle<float> ((float) (I.chipRow.getX() + f * (cw + 4)), (float) I.chipRow.getY(), (float) cw, (float) I.chipRow.getHeight());
                paintButton (g, r, f == I.sel, false, false, 3.0f);
                g.setColour (ink); g.setFont (font (9.0f, true)); g.drawText (juce::String (f + 1), r.toNearestInt(), juce::Justification::centred);
            }
            g.setColour (dim); g.setFont (font (9.0f)); g.drawText ("m = " + juce::String (I.mval(), 2), I.chipRow.getX() + s.frames * (cw + 4) + 6, I.chipRow.getY(), 80, I.chipRow.getHeight(), juce::Justification::centredLeft);
        }

        // coordinate system
        auto pr = I.plot.toFloat();
        g.setColour (juce::Colour (0xff0b0404)); g.fillRoundedRectangle (pr.expanded (1), 2.0f);
        {   // outside the LFO range -1..1
            g.setColour (juce::Colour::fromFloatRGBA (1, 0.2f, 0.15f, 0.07f));
            g.fillRect (pr.getX(), pr.getY(), pr.getWidth(), I.py (1.0) - pr.getY()); g.fillRect (pr.getX(), I.py (-1.0), pr.getWidth(), pr.getBottom() - I.py (-1.0));
        }
        g.setFont (font (8.5f));
        for (int k = 0; k <= 8; ++k)
        {
            const double x = k / 8.0; const bool major = k % 2 == 0;
            g.setColour (juce::Colours::white.withAlpha (major ? 0.13f : 0.05f)); g.drawVerticalLine ((int) I.px (x), pr.getY(), pr.getBottom());
            if (major) { g.setColour (dim); g.drawText (juce::String (x, 2), (int) I.px (x) - 18, I.plot.getBottom() + 2, 36, 11, juce::Justification::centred); }
        }
        for (double y : { -1.0, -0.5, 0.0, 0.5, 1.0 })
        {
            g.setColour (juce::Colours::white.withAlpha (y == 0.0 ? 0.3f : (std::abs (y) == 1.0 ? 0.2f : 0.08f))); g.drawHorizontalLine ((int) I.py (y), pr.getX(), pr.getRight());
            g.setColour (dim); g.drawText (juce::String (y, 1), I.plot.getX() - 32, (int) I.py (y) - 6, 28, 12, juce::Justification::centredRight);
        }
        g.setColour (juce::Colours::white.withAlpha (0.35f)); g.drawVerticalLine ((int) I.px (0.0), pr.getY(), pr.getBottom());   // the y axis

        if (I.ok)
        {
            // what APPLY would write: same dc / scale as render(); the preview curve is evaluated per pixel
            std::string e2; auto tab = render (s.text, s.frames, s.p, s.norm, s.dc, e2);
            float scale = 1.0f, mean = 0.0f;
            {   // reconstruct the scale and dc of the selected frame from the raw 256 points
                const double m = I.mval(); double sum = 0; for (int i = 0; i < P; ++i) sum += I.expr.eval ((double) i / P, m, s.p[0], s.p[1], s.p[2], s.p[3]);
                mean = s.dc ? (float) (sum / P) : 0.0f;
                if (s.norm)
                {
                    float peak = 0;
                    for (int f = 0; f < s.frames; ++f)
                    {
                        const double mm = s.frames > 1 ? (double) f / (s.frames - 1) : 0.0; double sm = 0; std::vector<double> raw ((size_t) P);
                        for (int i = 0; i < P; ++i) { raw[(size_t) i] = I.expr.eval ((double) i / P, mm, s.p[0], s.p[1], s.p[2], s.p[3]); sm += raw[(size_t) i]; }
                        const double mn = s.dc ? sm / P : 0.0; for (double v : raw) peak = juce::jmax (peak, (float) std::abs (v - mn));
                    }
                    scale = peak > 1e-6f ? 1.0f / peak : 1.0f;
                }
            }
            auto curve = [&] (double m, float alpha, float thick)
            {
                juce::Path p; const int W = juce::jmax (2, I.plot.getWidth()); bool first = true;
                for (int i = 0; i <= W; ++i)
                {
                    const double x = (double) i / W; const double v = (I.expr.eval (x, m, s.p[0], s.p[1], s.p[2], s.p[3]) - mean) * scale;
                    const float y = juce::jlimit (pr.getY() - 4.0f, pr.getBottom() + 4.0f, I.py (v)); const float X = I.px (x);
                    if (first) { p.startNewSubPath (X, y); first = false; } else p.lineTo (X, y);
                }
                g.setColour (juce::Colour (0xffff594e).withAlpha (alpha)); g.strokePath (p, juce::PathStrokeType (thick));
                return p;
            };
            juce::Graphics::ScopedSaveState ss (g); g.reduceClipRegion (I.plot.expanded (0, 1));
            if (s.frames > 1) for (int f = 0; f < s.frames; ++f) if (f != I.sel) curve (s.frames > 1 ? (double) f / (s.frames - 1) : 0.0, 0.12f, 1.0f);
            auto line = curve (I.mval(), 1.0f, 2.2f);
            juce::Path fill (line); fill.lineTo (pr.getRight(), I.py (0)); fill.lineTo (pr.getX(), I.py (0)); fill.closeSubPath();
            g.setColour (juce::Colour::fromFloatRGBA (1, 0.35f, 0.24f, 0.12f)); g.fillPath (fill);
            // the 256 sample points that go into the table (every 8th as a dot)
            if (! tab.empty() && I.sel < (int) tab.size())
                for (int i = 0; i < P; i += 8)
                { g.setColour (juce::Colours::white.withAlpha (0.55f)); g.fillEllipse (I.px ((double) i / P) - 1.5f, I.py (tab[(size_t) I.sel][(size_t) i]) - 1.5f, 3.0f, 3.0f); }
            // hover read-out
            if (I.hoverX >= I.plot.getX() && I.hoverX <= I.plot.getRight())
            {
                const double x = juce::jlimit (0.0, 1.0, (double) (I.hoverX - I.plot.getX()) / I.plot.getWidth()); const double v = (I.expr.eval (x, I.mval(), s.p[0], s.p[1], s.p[2], s.p[3]) - mean) * scale;
                g.setColour (juce::Colours::white.withAlpha (0.4f)); g.drawVerticalLine (I.hoverX, pr.getY(), pr.getBottom());
                g.setColour (juce::Colour (0xffffd24a)); g.fillEllipse (I.px (x) - 3.5f, juce::jlimit (pr.getY() - 3, pr.getBottom() + 3, I.py (v)) - 3.5f, 7.0f, 7.0f);
                g.setFont (mono (10.0f)); g.setColour (ink);
                const juce::String t = "x " + juce::String (x, 3) + "  f " + juce::String (v, 3);
                const int tx = I.hoverX + 8 + 120 > I.plot.getRight() ? I.hoverX - 128 : I.hoverX + 8;
                g.drawText (t, tx, I.plot.getY() + 2, 120, 12, juce::Justification::centredLeft);
            }
        }

        // tiles
        for (auto& t : I.tiles)
        {
            auto r = t.r.toFloat();
            if (t.kind == Impl::Bar)
            {
                paintInset (g, r, 3.0f); const float v = s.p[t.idx];
                g.setColour (juce::Colour (0xffff594e).withAlpha (0.55f)); g.fillRoundedRectangle (r.reduced (1.5f).withWidth ((r.getWidth() - 3.0f) * v), 2.0f);
                g.setColour (ink); g.setFont (font (9.0f, true)); g.drawText (t.text + "  " + juce::String (v, 2), t.r, juce::Justification::centred);
            }
            else if (t.kind == Impl::Frames)
            {
                paintButton (g, r, false, false, false, 3.0f);
                g.setColour (ink); g.setFont (font (9.0f, true)); g.drawText ("-    FRAMES " + juce::String (s.frames) + "    +", t.r, juce::Justification::centred);
            }
            else
            {
                const bool on = t.kind == Impl::Toggle && (t.idx == 0 ? s.norm : s.dc);
                paintButton (g, r, on, false, false, 3.0f);
                g.setColour (ink); g.setFont (font (8.5f, true)); g.drawText (t.text, t.r, juce::Justification::centred);
            }
        }
    }

    void LfoFormulaEditor::mouseDown (const juce::MouseEvent& e)
    {
        auto& I = *impl; auto& s = I.S();
        for (auto& t : I.tiles)
            if (t.r.contains (e.getPosition()))
            {
                if (t.kind == Impl::Bar) { I.drag = t.idx; mouseDrag (e); }
                else if (t.kind == Impl::Frames) { s.frames = juce::jlimit (1, F, s.frames + (e.x < t.r.getCentreX() ? -1 : 1)); I.sel = juce::jlimit (0, s.frames - 1, I.sel); I.store(); resized(); repaint(); }
                else if (t.fn) { t.fn(); repaint(); }
                return;
            }
        if (! I.chipRow.isEmpty() && I.chipRow.contains (e.getPosition()))
        {
            const int cw = juce::jmin (34, (I.chipRow.getWidth() - 4 * 15) / F); const int f = (e.x - I.chipRow.getX()) / (cw + 4);
            if (f >= 0 && f < s.frames) { I.sel = f; repaint(); }
        }
    }
    void LfoFormulaEditor::mouseDrag (const juce::MouseEvent& e)
    {
        auto& I = *impl;
        if (I.drag >= 0) for (auto& t : I.tiles) if (t.kind == Impl::Bar && t.idx == I.drag)
        { I.S().p[I.drag] = juce::jlimit (0.0f, 1.0f, (float) (e.x - t.r.getX()) / (float) t.r.getWidth()); repaint(); }
    }
    void LfoFormulaEditor::mouseUp (const juce::MouseEvent&) { if (impl->drag >= 0) { impl->drag = -1; impl->store(); } }
    void LfoFormulaEditor::mouseMove (const juce::MouseEvent& e) { impl->hoverX = impl->plot.contains (e.getPosition()) ? e.x : -1; repaint(); }
    void LfoFormulaEditor::mouseExit (const juce::MouseEvent&) { impl->hoverX = -1; repaint(); }
    void LfoFormulaEditor::mouseDoubleClick (const juce::MouseEvent& e)
    {
        auto& I = *impl; for (auto& t : I.tiles) if (t.kind == Impl::Bar && t.r.contains (e.getPosition())) { I.S().p[t.idx] = 0.5f; I.store(); repaint(); }
    }
}
