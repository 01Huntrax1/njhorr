// Envelope + LFO editors with the drag handles for the modulation sources.
#include <random>
#include "ModUi.h"
#include "../NjoEnv2.h"
#include "../NjoLfoTable.h"
#include "LfoTableEditor.h"
#include "LfoFormulaEditor.h"
#include "../NjoLfo2.h"
#include "../NjoLfo.h"
#include "../NjoFreq.h"
#include "../NjoA3Bank.h"
#include "../NjoSeqPresets.h"
#include "../NjoMelodicPresets.h"
#include "../NjoMorse.h"
#include "InspPanel.h"
#include "MidiFxEditors.h"
#include "PresetBrowserUi.h"
#include "../NjoTableVault.h"
#include "../NjoMfx.h"

namespace njo
{
    using namespace theme;

    namespace
    {
        const int kFxModes[6] = { 12, 9, 10, 11, 13, 14 };   // tabs PLINKO (board), GALTON, BOUNCE, CELLULAR, HANENBOW, LUMINARIA
        const int kGrids[] = { 0, 4, 8, 16, 32 };
        int gGrid = 0;                                    // shared by every editor instance
        std::vector<struct ModEditorsRefresh*> gAll;
        struct ModEditorsRefresh { virtual ~ModEditorsRefresh() = default; virtual void refreshAll() = 0; };

        LfoShapes& shapes (Ctx& c) { if (! c.lfoShapes) c.lfoShapes = std::make_shared<LfoShapes> (c); return *c.lfoShapes; }

        float builtinAt (int w, float p)
        {
            if (w == 0) return std::sin (6.2831853f * p);
            if (w == 1) return 4 * std::abs (p - 0.5f) - 1;
            if (w == 2) return p < 0.5f ? 1.0f : -1.0f;
            if (w == 4) return 2 * p - 1;
            if (w == 5) return 1 - 2 * p;
            return LfoShapes::sampleAt (LfoShapes::builtin (3), p);
        }
    }

    // ------------------------------------------------------------------ source chip (click = select, drag = modulation source)
    struct SourceChip : juce::Component
    {
        int src; bool on = false; std::function<void()> onClick;
        explicit SourceChip (int s) : src (s) { setMouseCursor (juce::MouseCursor::PointingHandCursor); setTooltip ({}); }
        void setTooltip (const juce::String&) {}
        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat().reduced (0.5f);
            auto col = srcColour (src);
            bool misc = src > 20;
            g.setColour (on ? col : juce::Colour (0xff111213)); g.fillRoundedRectangle (r, r.getHeight() / 2);
            g.setColour (col.withAlpha (on ? 1.0f : 0.8f)); g.drawRoundedRectangle (r, r.getHeight() / 2, 1.2f);
            g.setColour (on ? juce::Colour (0xff101112) : (misc ? col : ink)); g.setFont (font (9.0f, true));
            g.drawText (srcShort (src), getLocalBounds(), juce::Justification::centred);
        }
        void mouseUp (const juce::MouseEvent& e) override { if (! dragged && e.getDistanceFromDragStart() < 4 && onClick) onClick(); dragged = false; }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (dragged || e.getDistanceFromDragStart() < 5) return;
            auto* dc = juce::DragAndDropContainer::findParentDragContainerFor (this);
            if (dc == nullptr) return;
            dragged = true;
            juce::Image img (juce::Image::ARGB, 58, 20, true, juce::SoftwareImageType());
            { juce::Graphics g (img);
              g.setColour (srcColour (src)); g.fillRoundedRectangle (0, 0, 58, 20, 10.0f);
              g.setColour (juce::Colours::black); g.setFont (font (10.0f, true)); g.drawText (srcShort (src), 0, 0, 58, 20, juce::Justification::centred); }
            juce::Point<int> off (-29, -10);
            dc->startDragging (kModDrag + juce::String (src), this, juce::ScaledImage (img), true, &off);
        }
        bool dragged = false;
    };

    // ------------------------------------------------------------------ envelope display / MSEG editor
    // ADSR mode (params 267..): the classic curve, button "-> MSEG" converts it.  MSEG mode (params 7200 + 30 * e): up to 8 nodes
    // (time to reach it, level, curve of the segment before it), sustain node, loop region.  Drag nodes, drag the diamonds for the curve,
    // click on empty space adds a node, double click removes one, right click = sustain / loop menu.
    struct EnvCanvas : juce::Component
    {
        Ctx& ctx; EnvCanvas (Ctx& c) : ctx (c) {}
        static constexpr float pad = 10;
        int  E() const { return ctx.selectedEnv; }
        int  B() const { return 7200 + 30 * E(); }
        bool mseg() const { return ctx.get (B()) > 0.5f; }
        int  N() const { return juce::jlimit (2, 8, juce::roundToInt (ctx.get (B() + 1))); }
        int  sus() const { return juce::roundToInt (ctx.get (B() + 2)) - 1; }          // node index or -1
        bool loopOn() const { return ctx.get (B() + 3) > 0.5f; }
        int  loopS() const { return juce::jmin (juce::roundToInt (ctx.get (B() + 4)), juce::roundToInt (ctx.get (B() + 5))) - 1; }
        int  loopE() const { return juce::jmax (juce::roundToInt (ctx.get (B() + 4)), juce::roundToInt (ctx.get (B() + 5))) - 1; }
        float nT (int k) const { return ctx.get (B() + 6 + 3 * k); }
        float nL (int k) const { return ctx.get (B() + 7 + 3 * k); }
        float nC (int k) const { return ctx.get (B() + 8 + 3 * k); }
        void  setNode (int k, float t, float l, float c) { ctx.set (B() + 6 + 3 * k, t); ctx.set (B() + 7 + 3 * k, l); ctx.set (B() + 8 + 3 * k, c); }
        static float segW (float ms) { return juce::jmax (0.03f, std::sqrt (juce::jmax (ms, 0.0f) / 4000.0f)); }
        static float shape (float x, float c) { return std::pow (juce::jlimit (0.0f, 1.0f, x), std::exp (c * 2.5f)); }

        // screen layout of the nodes: cumulative width (with a gap behind the sustain node), total
        std::vector<float> cum; float tot = 1;
        void layoutNodes()
        {
            int n = N(); cum.assign ((size_t) n, 0.0f); float x = 0;
            for (int k = 0; k < n; ++k) { x += segW (nT (k)); cum[(size_t) k] = x; if (k == sus()) x += 0.14f; }
            tot = x;
        }
        float X (float f) const { return pad + f / tot * ((float) getWidth() - 2 * pad); }
        float Y (float a) const { return (float) getHeight() - pad - a * ((float) getHeight() - 2 * pad); }
        float nodeX (int k) const { return X (cum[(size_t) k]); }
        juce::Rectangle<float> btnMode() const { return { (float) getWidth() - 56, 3, 52, 15 }; }
        juce::Rectangle<float> btnLoop() const { return { (float) getWidth() - 100, 3, 40, 15 }; }

        void paint (juce::Graphics& g) override
        {
            auto bnd = getLocalBounds().toFloat();
            float W = bnd.getWidth(), H = bnd.getHeight();
            g.setColour (juce::Colour (0xff0b0404)); g.fillRoundedRectangle (bnd, 2.0f);
            g.setColour (juce::Colours::white.withAlpha (0.06f));
            for (int k = 1; k < 4; ++k) g.drawHorizontalLine ((int) Y (k / 4.0f), pad, W - pad);
            const bool bip = ctx.get (3100 + E()) > 0.5f;   // Bipolar: the curve is the same, the value is mapped to value * 2 - 1
            g.setColour (juce::Colours::white.withAlpha (bip ? 0.22f : 0.0f)); if (bip) g.drawHorizontalLine ((int) Y (0.5f), pad, W - pad);
            g.setColour (juce::Colours::white.withAlpha (0.45f)); g.setFont (font (8.5f, true));
            g.drawText (bip ? "+1" : "1", (int) W - 26, (int) Y (1.0f) + 12, 22, 11, juce::Justification::centredRight);
            g.drawText (bip ? "-1" : "0", (int) W - 26, (int) Y (0.0f) - 11, 22, 11, juce::Justification::centredRight);
            auto button = [&] (juce::Rectangle<float> r, const juce::String& t, bool on)
            {
                g.setColour (on ? blue.withAlpha (0.35f) : juce::Colours::white.withAlpha (0.08f)); g.fillRoundedRectangle (r, 3.0f);
                g.setColour (on ? blue : juce::Colours::white.withAlpha (0.55f)); g.drawRoundedRectangle (r, 3.0f, 1.0f);
                g.setFont (font (9.0f, true)); g.drawText (t, r.toNearestInt(), juce::Justification::centred);
            };
            if (! mseg()) { paintAdsr (g); button (btnMode(), "> MSEG", false); return; }
            layoutNodes(); int n = N();
            if (loopOn() && loopE() < n)
            {
                float x0 = loopS() > 0 ? nodeX (loopS() - 1) : X (0), x1 = nodeX (loopE());
                g.setColour (juce::Colour::fromFloatRGBA (1, 0.8f, 0.2f, 0.10f)); g.fillRect (x0, pad, x1 - x0, H - 2 * pad);
                g.setColour (juce::Colour::fromFloatRGBA (1, 0.8f, 0.2f, 0.5f)); g.drawVerticalLine ((int) x0, pad, H - pad); g.drawVerticalLine ((int) x1, pad, H - pad);
            }
            juce::Path p; p.startNewSubPath (X (0), Y (0)); float px = 0, py = 0;
            for (int k = 0; k < n; ++k)
            {
                float x1 = cum[(size_t) k], y1 = nL (k), c = nC (k);
                for (int s = 1; s <= 24; ++s) { float f = s / 24.0f; p.lineTo (X (px + (x1 - px) * f), Y (py + (y1 - py) * shape (f, c))); }
                px = x1; py = y1;
                if (k == sus()) { p.lineTo (X (px + 0.14f), Y (py)); px += 0.14f; }
            }
            juce::Path fill (p); fill.lineTo (X (px), Y (0)); fill.closeSubPath();
            g.setGradientFill (juce::ColourGradient (blue.withAlpha (0.30f), 0, 0, blue.withAlpha (0.03f), 0, H, false)); g.fillPath (fill);
            g.setColour (blue); g.strokePath (p, juce::PathStrokeType (2.0f));
            for (int k = 0; k < n; ++k)   // curve handles
            {
                float xa = k ? cum[(size_t) k - 1] + (k - 1 == sus() ? 0.14f : 0.0f) : 0.0f, xb = cum[(size_t) k];
                float ya = k ? nL (k - 1) : 0.0f, yb = nL (k), c = nC (k);
                juce::Path d; d.addRectangle (-3.5f, -3.5f, 7.0f, 7.0f);
                d.applyTransform (juce::AffineTransform::rotation (juce::MathConstants<float>::pi / 4).translated (X ((xa + xb) / 2), Y (ya + (yb - ya) * shape (0.5f, c))));
                g.setColour (juce::Colour (0xff0b0404)); g.fillPath (d); g.setColour (blue.brighter (0.4f)); g.strokePath (d, juce::PathStrokeType (1.3f));
            }
            for (int k = 0; k < n; ++k)
            {
                auto r = juce::Rectangle<float> (11, 11).withCentre ({ nodeX (k), Y (nL (k)) });
                bool s = k == sus();
                g.setColour (s ? juce::Colour (0xff7be07a) : juce::Colour (0xffd8e6ff)); g.fillEllipse (r);
                g.setColour (juce::Colour (0xff0b0404)); g.drawEllipse (r, 1.5f);
                g.setColour (juce::Colours::white.withAlpha (0.55f)); g.setFont (font (8.5f, true));
                g.drawText (juce::String (k + 1) + (s ? " S" : ""), (int) r.getX() - 6, (int) H - 15, 24, 11, juce::Justification::centredLeft);
            }
            g.setColour (juce::Colours::white.withAlpha (0.35f)); g.setFont (font (9.0f));
            g.drawText (juce::String (nT (0), 0) + " ms", (int) pad + 2, 4, 60, 11, juce::Justification::centredLeft);
            button (btnMode(), "ADSR", true); button (btnLoop(), "LOOP", loopOn());
        }

        void paintAdsr (juce::Graphics& g)
        {
            float W = (float) getWidth(), H = (float) getHeight();
            int b = envParam (E());
            float A = ctx.get (b), D = ctx.get (b + 1), S = ctx.get (b + 2), R = ctx.get (b + 3);
            auto x2 = [&] (int j) { return ctx.get (env2::envId (E(), j)); };
            const float dl = x2 (0), hd = x2 (1), ac = x2 (2), dc = x2 (3), rc = x2 (4), va = x2 (5), lvl = x2 (8); const bool lp = x2 (7) > 0.5f;
            const float peak = lvl * (1.0f - 0.5f * va), sus = S * peak;   // the display shows a medium velocity
            auto t = [] (float ms) { return std::sqrt (juce::jmax (ms, 0.0f) / 5000.0f); };
            float seg[6] = { dl > 0 ? juce::jmax (t (dl), 0.03f) : 0.0f, juce::jmax (t (A), 0.03f), hd > 0 ? juce::jmax (t (hd), 0.03f) : 0.0f, juce::jmax (t (D), 0.05f), 0.18f, juce::jmax (t (R), 0.05f) };
            float tt = 0; for (float v : seg) tt += v;
            auto XX = [&] (float f) { return pad + f / tt * (W - 2 * pad); };
            auto fall = [] (float q, float c) { float k = 5.0f + 6.0f * c; if (q >= 1) return 0.0f; if (std::abs (k) < 0.01f) return 1 - q; return (std::exp (-k * q) - std::exp (-k)) / (1 - std::exp (-k)); };
            float xs[7]; xs[0] = 0; for (int k = 0; k < 6; ++k) xs[k + 1] = xs[k] + seg[k];
            juce::Path p; p.startNewSubPath (XX (0), Y (0)); if (seg[0] > 0) p.lineTo (XX (xs[1]), Y (0));
            for (int k = 1; k <= 20; ++k) { float f = k / 20.0f; p.lineTo (XX (xs[1] + seg[1] * f), Y (peak * std::pow (f, std::pow (4.0f, -ac)))); }
            if (seg[2] > 0) p.lineTo (XX (xs[3]), Y (peak));
            for (int k = 1; k <= 20; ++k)
            {
                float f = k / 20.0f;
                float y = dc == 0 && ! lp ? sus + (peak - sus) * std::exp (-4 * f) : sus + (peak - sus) * fall (f, dc);
                p.lineTo (XX (xs[3] + seg[3] * f), Y (y));
            }
            p.lineTo (XX (xs[5]), Y (sus));
            for (int k = 1; k <= 20; ++k) { float f = k / 20.0f; p.lineTo (XX (xs[5] + seg[5] * f), Y (sus * (rc == 0 ? std::exp (-4 * f) : fall (f, rc)))); }
            p.lineTo (XX (xs[6]), Y (0));
            g.setGradientFill (juce::ColourGradient (blue.withAlpha (0.30f), 0, 0, blue.withAlpha (0.03f), 0, H, false)); g.fillPath (p);
            g.setColour (blue); g.strokePath (p, juce::PathStrokeType (2.0f));
            if (lp) { g.setColour (juce::Colour::fromFloatRGBA (1, 0.8f, 0.2f, 0.5f)); g.drawVerticalLine ((int) XX (xs[1]), pad, H - pad); g.drawVerticalLine ((int) XX (xs[4]), pad, H - pad); }
            g.setColour (juce::Colours::white.withAlpha (0.45f)); g.setFont (font (8.5f, true));
            const char* l[6] = { dl > 0 ? "DL" : "", "A", hd > 0 ? "H" : "", "D", "S", "R" };
            for (int k = 0; k < 6; ++k) if (seg[k] > 0) g.drawText (l[k], (int) XX (xs[k]) + 4, (int) H - 26, 14, 14, juce::Justification::centredLeft);
        }

        // ---- editing
        void convertFromAdsr()
        {
            int b = envParam (E()); float A = ctx.get (b), D = ctx.get (b + 1), S = ctx.get (b + 2), R = ctx.get (b + 3);
            ctx.set (B() + 1, 3); ctx.set (B() + 2, 2); ctx.set (B() + 3, 0); ctx.set (B() + 4, 1); ctx.set (B() + 5, 2);
            setNode (0, A, 1.0f, 0.0f); setNode (1, D, S, -0.6f); setNode (2, R, 0.0f, -0.6f);
            ctx.set (B(), 1);
        }
        void insertNode (int k, float t, float l)
        {
            int n = N(); if (n >= 8) return;
            for (int j = n; j > k; --j) setNode (j, nT (j - 1), nL (j - 1), nC (j - 1));
            setNode (k, t, l, 0.0f);
            ctx.set (B() + 1, (float) n + 1);
            if (sus() >= k) ctx.set (B() + 2, (float) sus() + 2);
            if (ctx.get (B() + 4) - 1 >= k) ctx.set (B() + 4, juce::jmin (8.0f, ctx.get (B() + 4) + 1));
            if (ctx.get (B() + 5) - 1 >= k) ctx.set (B() + 5, juce::jmin (8.0f, ctx.get (B() + 5) + 1));
        }
        void removeNode (int k)
        {
            int n = N(); if (n <= 2) return;
            if (k + 1 < n) ctx.set (B() + 6 + 3 * (k + 1), nT (k + 1) + nT (k));   // the next segment takes over the time
            for (int j = k; j < n - 1; ++j) setNode (j, nT (j + 1), nL (j + 1), nC (j + 1));
            ctx.set (B() + 1, (float) n - 1);
            int s = sus(); if (s == k) ctx.set (B() + 2, 0); else if (s > k) ctx.set (B() + 2, (float) s);
            for (int q = 4; q <= 5; ++q) { float v = ctx.get (B() + q); if (v - 1 >= k && v > 1) ctx.set (B() + q, v - 1); }
        }
        struct Hit { int kind = 0, k = 0; };   // 1 node, 2 curve handle
        Hit hit (float mx, float my)
        {
            layoutNodes(); int n = N();
            for (int k = 0; k < n; ++k) if (std::hypot (nodeX (k) - mx, Y (nL (k)) - my) < 10) return { 1, k };
            for (int k = 0; k < n; ++k)
            {
                float xa = k ? cum[(size_t) k - 1] + (k - 1 == sus() ? 0.14f : 0.0f) : 0.0f, xb = cum[(size_t) k];
                float ya = k ? nL (k - 1) : 0.0f;
                if (std::hypot (X ((xa + xb) / 2) - mx, Y (ya + (nL (k) - ya) * shape (0.5f, nC (k))) - my) < 9) return { 2, k };
            }
            return {};
        }
        Hit dragHit; float tot0 = 1, xprev0 = 0, y0 = 0, c0 = 0; bool dragging = false;
        void mouseDown (const juce::MouseEvent& e) override
        {
            auto pt = e.position;
            if (! mseg()) { if (btnMode().contains (pt)) convertFromAdsr(); return; }
            if (btnMode().contains (pt)) { ctx.set (B(), 0); return; }
            if (btnLoop().contains (pt)) { ctx.set (B() + 3, loopOn() ? 0.0f : 1.0f); return; }
            auto h = hit (pt.x, pt.y);
            if (e.mods.isPopupMenu()) { if (h.kind == 1) nodeMenu (h.k); return; }
            if (h.kind == 0)
            {
                int n = N(); if (n >= 8) return;
                int k = n; for (int j = 0; j < n; ++j) if (pt.x < nodeX (j)) { k = j; break; }
                float lvl = juce::jlimit (0.0f, 1.0f, 1.0f - (pt.y - pad) / ((float) getHeight() - 2 * pad));
                float t = 300.0f;
                if (k < n)
                {
                    float xa = k ? nodeX (k - 1) : X (0), xb = nodeX (k), fr = juce::jlimit (0.1f, 0.9f, (pt.x - xa) / juce::jmax (1.0f, xb - xa));
                    float old = nT (k); t = old * fr; ctx.set (B() + 6 + 3 * k, old - t);
                }
                insertNode (k, t, lvl);
                h = { 1, k };
            }
            layoutNodes(); dragHit = h; tot0 = tot; y0 = pt.y; c0 = nC (h.k); dragging = true;
            xprev0 = h.k ? nodeX (h.k - 1) : X (0);
            if (h.kind == 1 && h.k > 0 && h.k - 1 == sus()) xprev0 += 0.14f / tot * ((float) getWidth() - 2 * pad);
        }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (! dragging || e.mods.isPopupMenu()) return;
            auto pt = e.position; int k = dragHit.k;
            if (dragHit.kind == 1)
            {
                float lvl = juce::jlimit (0.0f, 1.0f, 1.0f - (pt.y - pad) / ((float) getHeight() - 2 * pad));
                if (std::abs (lvl - 0.5f) < 0.02f) lvl = 0.5f;
                float w = juce::jmax (0.0f, (pt.x - xprev0) / ((float) getWidth() - 2 * pad) * tot0);
                float ms = juce::jlimit (0.0f, 10000.0f, std::round (4000.0f * w * w));
                if (w < 0.035f) ms = 0.0f;
                setNode (k, ms, lvl, nC (k));
            }
            else
            {
                float ya = k ? nL (k - 1) : 0.0f; float dir = nL (k) >= ya ? 1.0f : -1.0f;
                ctx.set (B() + 8 + 3 * k, juce::jlimit (-1.0f, 1.0f, c0 + (pt.y - y0) / 70.0f * dir));
            }
        }
        void mouseUp (const juce::MouseEvent&) override { dragging = false; }
        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            if (! mseg()) return;
            auto h = hit (e.position.x, e.position.y);
            if (h.kind == 1) removeNode (h.k); else if (h.kind == 2) ctx.set (B() + 8 + 3 * h.k, 0);
        }
        void nodeMenu (int k)
        {
            juce::PopupMenu m;
            m.addItem (1, "Sustain here", true, sus() == k); m.addItem (2, "No sustain", sus() >= 0);
            m.addSeparator();
            m.addItem (3, "Loop starts here"); m.addItem (4, "Loop ends here"); m.addItem (5, loopOn() ? "Loop off" : "Loop on");
            m.addSeparator(); m.addItem (6, "Straight segment"); m.addItem (7, "Delete node", N() > 2);
            m.showMenuAsync (juce::PopupMenu::Options(), [this, k] (int r)
            {
                if (r == 1) ctx.set (B() + 2, (float) k + 1); else if (r == 2) ctx.set (B() + 2, 0);
                else if (r == 3) { ctx.set (B() + 4, (float) k + 1); if (loopE() < k) ctx.set (B() + 5, (float) k + 1); ctx.set (B() + 3, 1); }
                else if (r == 4) { ctx.set (B() + 5, (float) k + 1); if (loopS() > k) ctx.set (B() + 4, (float) k + 1); ctx.set (B() + 3, 1); }
                else if (r == 5) ctx.set (B() + 3, loopOn() ? 0.0f : 1.0f);
                else if (r == 6) ctx.set (B() + 8 + 3 * k, 0);
                else if (r == 7) removeNode (k);
            });
        }
    };

    // ------------------------------------------------------------------ LFO shape canvas
    struct LfoCanvas : juce::Component
    {
        Ctx& ctx; std::function<void()> changed;
        explicit LfoCanvas (Ctx& c) : ctx (c) {}
        static constexpr float pad = 10;
        float px (float x) const { return pad + x * (getWidth() - 2 * pad); }
        float py (float y) const { return getHeight() / 2.0f - y * (getHeight() / 2.0f - pad); }
        float ix (float X) const { return (X - pad) / (getWidth() - 2 * pad); }
        float iy (float Y) const { return (getHeight() / 2.0f - Y) / (getHeight() / 2.0f - pad); }
        int lfo() const { return ctx.selectedLfo; }
        int wave() const { return juce::roundToInt (ctx.get (lfoWaveParam (lfo()))); }
        bool drawn() { return shapes (ctx).isDrawn (lfo()) || wave() == LFO_DRAWN; }

        void paint (juce::Graphics& g) override
        {
            float W = (float) getWidth(), H = (float) getHeight();
            int i = lfo(), w = wave(); bool dr = drawn();
            const std::vector<LfoPoint>* P = dr ? &shapes (ctx).points (i) : nullptr;
            g.setColour (juce::Colour (0xff0b0404)); g.fillRoundedRectangle (getLocalBounds().toFloat(), 2.0f);
            int grid = kGrids[gGrid], xs = grid ? grid : 8, ys = grid ? juce::jmax (2, grid / 2) : 4;
            for (int k = 0; k <= xs; ++k)
            {
                g.setColour (juce::Colours::white.withAlpha (k % (grid ? juce::jmax (1, xs / 4) : 2) == 0 ? 0.13f : 0.05f));
                g.drawVerticalLine ((int) std::round (px ((float) k / xs)), 0, H);
            }
            for (int k = -ys; k <= ys; ++k)
            {
                g.setColour (juce::Colours::white.withAlpha (k == 0 ? 0.22f : 0.05f));
                g.drawHorizontalLine ((int) std::round (py ((float) k / ys)), 0, W);
            }
            const int li = lfo();
            auto x2 = [&] (int j) { return ctx.get (lfo2::lfoId (li, j)); };
            auto fn = [&] (float p)
            {
                float sk = x2 (3); if (std::abs (sk) > 0.001f) p = std::pow (p, std::pow (2.0f, sk * 2.0f));
                float v;
                if (w == LFO_TABLE)
                {
                    if (! ctx.lfoTables) ctx.lfoTables = std::make_shared<LfoTables> (ctx);
                    auto& T = *ctx.lfoTables; int nf = T.count (li);
                    float fp = juce::jlimit (0.0f, 1.0f, x2 (8)) * (float) (nf - 1); int fa = juce::jmin ((int) fp, nf - 1), fb = juce::jmin (fa + 1, nf - 1); float ff = fp - (float) fa;
                    float ph = juce::jlimit (0.0f, 1.0f, p) * 256.0f; int i0 = (int) ph & 255, i1 = (i0 + 1) & 255; float fr = ph - std::floor (ph);
                    auto rd = [&] (int f) { auto& d = T.frame (li, f); return d[(size_t) i0] + (d[(size_t) i1] - d[(size_t) i0]) * fr; };
                    float a = rd (fa); v = fb == fa ? a : a + (rd (fb) - a) * ff;
                }
                else v = P ? LfoShapes::sampleAt (*P, p) : builtinAt (w, p);
                float n = x2 (4);
                if (n >= 1.5f) { float q = std::floor ((v * 0.5f + 0.5f) * n - 0.0001f); v = juce::jlimit (0.0f, n - 1.0f, q) / (n - 1.0f) * 2.0f - 1.0f; }
                return v * x2 (7);
            };
            juce::Path line;
            for (int k = 0; k <= 400; ++k) { float p = k / 400.0f; if (k == 0) line.startNewSubPath (px (p), py (fn (p))); else line.lineTo (px (p), py (fn (p))); }
            juce::Path fill (line); fill.lineTo (px (1), py (0)); fill.lineTo (px (0), py (0)); fill.closeSubPath();
            g.setColour (dr ? juce::Colour::fromFloatRGBA (1, 0.35f, 0.24f, 0.16f) : juce::Colour::fromFloatRGBA (0.63f, 0.63f, 0.67f, 0.10f)); g.fillPath (fill);
            g.setColour (dr ? juce::Colour (0xffff594e) : juce::Colour (0xff9096a0)); g.strokePath (line, juce::PathStrokeType (2.0f));
            if (P)
            {
                for (size_t k = 0; k + 1 < P->size(); ++k)
                {
                    auto& a = (*P)[k]; auto& b = (*P)[k + 1];
                    if (b.x - a.x < 0.02f) continue;
                    float mx = (a.x + b.x) / 2, my = LfoShapes::curve (a.y, b.y, a.c, 0.5f);
                    juce::Path d; d.addRectangle (-4.0f, -4.0f, 8.0f, 8.0f);
                    d.applyTransform (juce::AffineTransform::rotation (juce::MathConstants<float>::pi / 4).translated (px (mx), py (my)));
                    g.setColour (juce::Colour (0xff2a1110)); g.fillPath (d);
                    g.setColour (juce::Colour (0xffffa59e)); g.strokePath (d, juce::PathStrokeType (1.5f));
                }
                for (auto& q : *P)
                {
                    auto e = juce::Rectangle<float> (11, 11).withCentre ({ px (q.x), py (q.y) });
                    g.setColour (juce::Colour (0xffffd9cf)); g.fillEllipse (e);
                    g.setColour (juce::Colour (0xffff3e30)); g.drawEllipse (e, 2.0f);
                }
            }
            else
            {
                g.setColour (juce::Colours::white.withAlpha (0.35f)); g.setFont (font (11.0f));
                g.drawText (w == LFO_TABLE ? "wavetable - Pos picks the frame - EDIT TABLE to draw it, or drop a .wav here" : "built-in shape - click to draw your own", 14, (int) H - 24, (int) W - 20, 16, juce::Justification::centredLeft);
            }
        }

        struct Hit { int kind = 0, k = 0; };   // 1 point, 2 curve handle
        Hit hit (const std::vector<LfoPoint>& P, float X, float Y) const
        {
            for (size_t k = 0; k < P.size(); ++k) if (std::hypot (px (P[k].x) - X, py (P[k].y) - Y) < 11) return { 1, (int) k };
            for (size_t k = 0; k + 1 < P.size(); ++k)
            {
                auto& a = P[k]; auto& b = P[k + 1];
                if (b.x - a.x < 0.02f) continue;
                if (std::hypot (px ((a.x + b.x) / 2) - X, py (LfoShapes::curve (a.y, b.y, a.c, 0.5f)) - Y) < 10) return { 2, (int) k };
            }
            return {};
        }
        float snapX (float x) const { int gr = kGrids[gGrid]; return gr ? std::round (x * gr) / gr : x; }
        float snapY (float y) const { int gr = kGrids[gGrid]; if (! gr) return y; int s = juce::jmax (2, gr / 2); return std::round (y * s) / s; }

        Hit dragHit; float y0 = 0, c0 = 0; bool dragging = false;
        void commit (bool final) { shapes (ctx).commit (lfo(), final); if (changed) changed(); }

        void mouseDown (const juce::MouseEvent& e) override
        {
            auto& P = shapes (ctx).points (lfo());
            float X = e.position.x, Y = e.position.y;
            auto h = hit (P, X, Y);
            if (h.kind == 0)
            {
                float x = juce::jlimit (0.004f, 0.996f, snapX (ix (X))), y = juce::jlimit (-1.0f, 1.0f, snapY (iy (Y)));
                size_t k = 0; while (k < P.size() && P[k].x < x) ++k;
                if (k == 0 || k >= P.size()) return;
                P.insert (P.begin() + (long) k, { x, y, 0.0f });
                h = { 1, (int) k };
                commit (false);
            }
            dragHit = h; y0 = Y; c0 = h.kind == 2 ? P[(size_t) h.k].c : 0.0f; dragging = true;
        }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (! dragging) return;
            auto& P = shapes (ctx).points (lfo());
            float X = e.position.x, Y = e.position.y;
            if (dragHit.kind == 1)
            {
                auto& q = P[(size_t) dragHit.k];
                q.y = juce::jlimit (-1.0f, 1.0f, snapY (iy (Y)));
                if (dragHit.k > 0 && dragHit.k < (int) P.size() - 1)
                    q.x = juce::jmax (P[(size_t) dragHit.k - 1].x + 0.002f, juce::jmin (P[(size_t) dragHit.k + 1].x - 0.002f, snapX (ix (X))));
            }
            else
            {
                auto& a = P[(size_t) dragHit.k]; auto& b = P[(size_t) dragHit.k + 1];
                float dir = b.y > a.y ? 1.0f : (b.y < a.y ? -1.0f : 1.0f);
                a.c = juce::jlimit (-1.0f, 1.0f, c0 + (Y - y0) / 70.0f * dir);
            }
            commit (false);
        }
        void mouseUp (const juce::MouseEvent&) override { if (dragging) { dragging = false; commit (true); } }
        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            auto& P = shapes (ctx).points (lfo());
            auto h = hit (P, e.position.x, e.position.y);
            if (h.kind == 1 && h.k > 0 && h.k < (int) P.size() - 1) P.erase (P.begin() + h.k);
            else if (h.kind == 2) P[(size_t) h.k].c = 0;
            else return;
            commit (true);
        }
    };

    // ------------------------------------------------------------------ the editor
    struct ModEditors::Impl : Ctx::Listener, ModEditorsRefresh
    {
        Ctx& ctx; ModEditors& owner;
        juce::OwnedArray<SourceChip> lfoChips, envChips, miscChips;
        EnvCanvas envCv; LfoCanvas lfoCv;
        juce::OwnedArray<ParamWidget> envKnobs, lfoKnobs, modeBtn, syncBtn, envPol, lfoPol;   // lfoPol: Unipolar / Bipolar of the LFOs (ids 3111 + i)
        std::unique_ptr<ParamWidget> velPol;     // Unipolar / Bipolar switches of the envelopes (ids 3100 + i) and of Velocity (3110)
        juce::Rectangle<int> envPolLbl, velPolLbl, lfoPolLbl;
        int view = 0;                       // see ModEditors::setView
        bool fileHover = false;             // a file is dragged over the LFO display
        juce::Rectangle<int> lfoColRect;
        juce::OwnedArray<MiniSelect> divSel;
        juce::OwnedArray<ParamWidget> envX, envLoop;   // envelope extras: 8 knobs (Delay, Hold, A / D / R Curve, Vel, Key, Level) and Loop of every mod envelope
        juce::OwnedArray<ParamWidget> lfoX, keyBtn, intBtn;   // LFO extras: 8 knobs (Skew, Steps, Jitter, Spread, Depth, Pos, Ratio, Fine), Key follow, Interp
        struct TableBtn : juce::Component
        {
            Ctx* ctx = nullptr; std::function<void()> changed;
            int wp() const { return lfoWaveParam (ctx->selectedLfo); }
            bool on() const { return juce::roundToInt (ctx->get (wp())) == LFO_TABLE; }
            void paint (juce::Graphics& g) override
            {
                paintButton (g, getLocalBounds().toFloat(), on(), false, false, 3.0f);
                g.setColour (ink); g.setFont (font (9.0f, true)); g.drawText ("TABLE", getLocalBounds(), juce::Justification::centred);
            }
            void mouseDown (const juce::MouseEvent&) override { ctx->begin (wp()); ctx->set (wp(), on() ? 0.0f : (float) LFO_TABLE); ctx->end (wp()); if (changed) changed(); }
        } tableBtn;
        struct TextBtn : juce::Component
        {
            juce::String text; std::function<void()> click;
            void paint (juce::Graphics& g) override
            {
                paintButton (g, getLocalBounds().toFloat(), false, isMouseOver(), false, 3.0f);
                g.setColour (ink); g.setFont (font (9.0f, true)); g.drawText (text, getLocalBounds(), juce::Justification::centred);
            }
            void mouseDown (const juce::MouseEvent&) override { if (click) click(); }
        } presetBtn, editTab, formulaTab, vaultTab;
        std::unique_ptr<LfoTableEditor> tabEd;
        std::unique_ptr<LfoFormulaEditor> fmlEd;

        // ---- user LFO presets: <root>/LfoPresets/<name>.njolfo (every parameter of one LFO + its drawn shape)
        juce::File presetDir() const { return ctx.be.rootFolder().getChildFile ("LfoPresets"); }
        static std::vector<int> lfoParamIds (int i)
        {
            std::vector<int> v { 247 + 2 * i, 248 + 2 * i, 502 + 2 * i, 503 + 2 * i, 3111 + i };
            for (int k = 0; k < 5; ++k) v.push_back (882 + 5 * i + k);
            for (int k = 0; k < 10; ++k) v.push_back (lfo2::lfoId (i, k));
            return v;
        }
        void savePreset (const juce::String& rawName)
        {
            auto name = rawName.trim(); if (name.isEmpty()) return;
            int i = ctx.selectedLfo; auto* o = new juce::DynamicObject();
            auto* pr = new juce::DynamicObject();
            for (int id : lfoParamIds (i)) pr->setProperty (juce::String (id - 0), (double) ctx.get (id));
            o->setProperty ("format", "njohrr-lfo"); o->setProperty ("name", name); o->setProperty ("params", juce::var (pr));
            if (shapes (ctx).isDrawn (i))
            {
                juce::Array<juce::var> pts;
                for (auto& pt : shapes (ctx).points (i)) { juce::Array<juce::var> q; q.add (pt.x); q.add (pt.y); q.add (pt.c); pts.add (juce::var (q)); }
                o->setProperty ("points", juce::var (pts));
            }
            auto dir = presetDir(); dir.createDirectory();
            auto f = dir.getChildFile (juce::File::createLegalFileName (name) + ".njolfo");
            f.replaceWithText (juce::JSON::toString (juce::var (o), true));
            ctx.status ("LFO PRESET SAVED: " + name.toUpperCase());
        }
        void loadPreset (const juce::File& f)
        {
            auto v = juce::JSON::parse (f.loadFileAsString()); if (! v.isObject() || v.getProperty ("format", {}).toString() != "njohrr-lfo") return;
            int i = ctx.selectedLfo; auto pr = v.getProperty ("params", {});
            if (auto* d = pr.getDynamicObject())
                for (auto& nv : d->getProperties())
                {
                    int id = nv.name.toString().getIntValue();
                    // the saved ids belong to the LFO the preset was made on: map them to the selected one
                    int src = -1; for (int j = 0; j < 10 && src < 0; ++j) { auto ids = lfoParamIds (j); if (std::find (ids.begin(), ids.end(), id) != ids.end()) src = j; }
                    if (src < 0) continue;
                    auto a = lfoParamIds (src), b = lfoParamIds (i); size_t k = (size_t) (std::find (a.begin(), a.end(), id) - a.begin());
                    ctx.begin (b[k]); ctx.set (b[k], (float) (double) nv.value); ctx.end (b[k]);
                }
            auto pts = v.getProperty ("points", {});
            if (pts.isArray())
            {
                std::vector<LfoPoint> P;
                for (auto& q : *pts.getArray()) if (q.isArray() && q.size() >= 3) P.push_back ({ (float) (double) q[0], (float) (double) q[1], (float) (double) q[2] });
                if (P.size() >= 2) { shapes (ctx).setPoints (i, P); shapes (ctx).commit (i, true); }
            }
            else shapes (ctx).reset (i);
            for (auto* a : gAll) a->refreshAll();
            ctx.status ("LFO PRESET LOADED: " + f.getFileNameWithoutExtension().toUpperCase());
        }
        // LFO table vault: <root>/Tables/LFO/** as an explorer; a click loads the file as the table of the selected LFO, SAVE AS writes its frames as a wav
        void tableVault()
        {
            const int li = ctx.selectedLfo;
            njo::tablevault::Hooks h;
            h.load = [this, li] (const juce::File& f)
            {
                if (! ctx.lfoTables) ctx.lfoTables = std::make_shared<LfoTables> (ctx);
                juce::String msg; const bool ok = ctx.lfoTables->importFile (li, f, msg);
                if (ok) ctx.set (lfoWaveParam (li), (float) LFO_TABLE);
                ctx.status ("LFO " + juce::String (li + 1) + ": " + msg);
                for (auto* a : gAll) a->refreshAll();
                return ok;
            };
            h.current = [this, li]
            {
                std::vector<float> v; if (! ctx.lfoTables) ctx.lfoTables = std::make_shared<LfoTables> (ctx);
                for (int k = 0; k < ctx.lfoTables->count (li); ++k) { auto& fr = ctx.lfoTables->frame (li, k); v.insert (v.end(), fr.begin(), fr.end()); }
                return njo::tablevault::expandFrames (v, LfoTables::points, 2048, true);
            };
            auto src = njo::tablevault::makeSource (ctx.be.rootFolder(), "LFO", "LFO table vault", "vault-LFO", h); src.defaultName = "My LFO table";
            njo::pbrowse::open (vaultTab, std::move (src));
        }
        void presetMenu()
        {
            njo::pbrowse::Source src; src.key = "lfo"; src.title = "LFO presets"; src.root = ctx.be.rootFolder(); src.defaultName = "My LFO " + juce::String (ctx.selectedLfo + 1);
            const auto dir = presetDir();
            src.list = [dir] { std::vector<njo::pbrowse::Item> L; auto files = dir.findChildFiles (juce::File::findFiles, false, "*.njolfo"); files.sort(); for (auto& f : files) L.push_back ({ f.getFileName(), f.getFileNameWithoutExtension(), "User", true }); return L; };
            src.apply = [this, dir] (const njo::pbrowse::Item& it) { auto f = dir.getChildFile (it.id); if (! f.existsAsFile()) return false; loadPreset (f); return true; };
            src.saveAs = [this] (const juce::String& n, const juce::String&) { savePreset (n); };
            src.rename = [dir] (const njo::pbrowse::Item& it, const juce::String& n) { auto f = dir.getChildFile (it.id); return f.moveFileTo (f.getSiblingFile (juce::File::createLegalFileName (n) + ".njolfo")); };
            src.remove = [dir] (const njo::pbrowse::Item& it) { return dir.getChildFile (it.id).deleteFile(); };
            src.reveal = [dir] { dir.createDirectory(); dir.revealToUser(); };
            njo::pbrowse::open (presetBtn, std::move (src));   // no snapshot: an audition of an LFO preset cannot be taken back, so it is off
        }
        MiniSelect shape;
        struct GridButton : juce::Component
        {
            std::function<void()> click;
            void paint (juce::Graphics& g) override
            {
                paintButton (g, getLocalBounds().toFloat(), false, false, false, 3.0f);
                g.setColour (ink); g.setFont (font (9.0f, true));
                g.drawText (kGrids[gGrid] ? "GRID 1/" + juce::String (kGrids[gGrid]) : juce::String ("GRID OFF"), getLocalBounds(), juce::Justification::centred);
            }
            void mouseDown (const juce::MouseEvent&) override { if (click) click(); }
        } grid;
        bool full = false; juce::Rectangle<int> helpRect, shapeLabel;

        Impl (Ctx& c, ModEditors& o) : ctx (c), owner (o), envCv (c), lfoCv (c)
        {
            ctx.addListener (this); gAll.push_back (this);
            lfoCv.changed = [] { for (auto* a : gAll) a->refreshAll(); };
            for (int i = 0; i < 10; ++i)
            {
                auto* l = lfoChips.add (new SourceChip (1 + i)); l->onClick = [this, i] { ctx.selectedLfo = i; for (auto* a : gAll) a->refreshAll(); };
                auto* e = envChips.add (new SourceChip (11 + i)); e->onClick = [this, i] { ctx.selectedEnv = i; for (auto* a : gAll) a->refreshAll(); };
                owner.addAndMakeVisible (l); owner.addAndMakeVisible (e);
            }
            for (int n = 21; n <= 23; ++n) { auto* m = miscChips.add (new SourceChip (n)); owner.addAndMakeVisible (m); }
            owner.addAndMakeVisible (envCv); owner.addAndMakeVisible (lfoCv);
            for (int i = 0; i < 10; ++i) { auto* b = static_cast<ButtonsWidget*> (envPol.add (makeWidget (ctx, 3100 + i, false).release())); b->setShowLabel (false); owner.addChildComponent (b); }
            { auto* b = static_cast<ButtonsWidget*> (makeWidget (ctx, 3110, false).release()); b->setShowLabel (false); velPol.reset (b); owner.addAndMakeVisible (b); }
            for (int i = 0; i < 10; ++i)
            {
                for (int k = 0; k < 4; ++k) { auto* w = envKnobs.add (makeWidget (ctx, envParam (i) + k, true).release()); w->setLook (true); owner.addChildComponent (w); }
                static const int ek[8] = { 0, 1, 2, 3, 4, 5, 6, 8 };
                for (int k : ek) { auto* w = envX.add (makeWidget (ctx, env2::envId (i, k), true).release()); w->setLook (true); owner.addChildComponent (w); }
                { auto* lb = static_cast<ButtonsWidget*> (envLoop.add (makeWidget (ctx, env2::envId (i, 7), false).release())); lb->setShowLabel (false); owner.addChildComponent (lb); }
                int ks[5] = { lfoRateParam (i), lfoModeParam (i) + 1, lfoModeParam (i) + 2, lfoModeParam (i) + 3, lfoModeParam (i) + 4 };
                for (int k : ks) { auto* w = lfoKnobs.add (makeWidget (ctx, k, true).release()); w->setLook (true); owner.addChildComponent (w); }
                auto* m = static_cast<ButtonsWidget*> (modeBtn.add (makeWidget (ctx, lfoModeParam (i), false).release())); m->setShowLabel (false); owner.addChildComponent (m);
                auto* lp = static_cast<ButtonsWidget*> (lfoPol.add (makeWidget (ctx, 3111 + i, false).release())); lp->setShowLabel (false); owner.addChildComponent (lp);
                auto* s = static_cast<ButtonsWidget*> (syncBtn.add (makeWidget (ctx, lfoSyncParam (i), false).release())); s->setShowLabel (false); owner.addChildComponent (s);
                auto* d = divSel.add (new MiniSelect());
                int dp = lfoDivParam (i);
                d->names = syncDivs();
                d->getIndex = [this, dp] { return juce::roundToInt (ctx.get (dp)); };
                d->setIndex = [this, dp] (int v) { ctx.begin (dp); ctx.set (dp, (float) v); ctx.end (dp); };
                owner.addChildComponent (d);
                static const int xk[9] = { 3, 4, 5, 6, 7, 8, 10, 11, 2 };
                for (int k : xk) { auto* w = lfoX.add (makeWidget (ctx, lfo2::lfoId (i, k), true).release()); w->setLook (true); owner.addChildComponent (w); }
                auto* kb = static_cast<ButtonsWidget*> (keyBtn.add (makeWidget (ctx, lfo2::lfoId (i, 0), false).release())); kb->setShowLabel (false); owner.addChildComponent (kb);
                auto* ib = static_cast<ButtonsWidget*> (intBtn.add (makeWidget (ctx, lfo2::lfoId (i, 9), false).release())); ib->setShowLabel (false); owner.addChildComponent (ib);
            }
            tabEd = std::make_unique<LfoTableEditor> (ctx); owner.addChildComponent (*tabEd);
            editTab.text = "EDIT TABLE"; editTab.click = [this] { tabEd->setBounds (owner.getLocalBounds()); tabEd->open(); tabEd->toFront (false); }; owner.addChildComponent (editTab);
            tabEd->onClose = [this] { refreshAll(); };
            fmlEd = std::make_unique<LfoFormulaEditor> (ctx); owner.addChildComponent (*fmlEd);
            formulaTab.text = "FORMULA"; formulaTab.click = [this] { fmlEd->setBounds (owner.getLocalBounds()); fmlEd->open(); fmlEd->toFront (true); }; owner.addAndMakeVisible (formulaTab);
            vaultTab.text = "VAULT"; vaultTab.click = [this] { tableVault(); }; owner.addAndMakeVisible (vaultTab);
            fmlEd->onClose = [this] { refreshAll(); };
            presetBtn.text = "LFO PRESETS"; presetBtn.click = [this] { presetMenu(); }; owner.addAndMakeVisible (presetBtn);
            tableBtn.ctx = &ctx; tableBtn.changed = [this] { for (auto* a : gAll) a->refreshAll(); };
            owner.addAndMakeVisible (tableBtn);
            // shape menu: built-in waves, drawn presets, "Drawn"
            for (auto& p : lfoPresets()) shape.names.add (p.name);
            shape.extraItem = (int) lfoPresets().size(); shape.extraName = "Drawn";
            shape.getIndex = [this] { int i = ctx.selectedLfo; int w = juce::roundToInt (ctx.get (lfoWaveParam (i)));
                                      return (shapes (ctx).isDrawn (i) || w == LFO_DRAWN) ? (int) lfoPresets().size() : juce::jlimit (0, (int) lfoPresets().size() - 1, w); };
            shape.setIndex = [this] (int idx) { applyPreset (ctx.selectedLfo, idx); };
            owner.addAndMakeVisible (shape);
            grid.click = [] { gGrid = (gGrid + 1) % 5; for (auto* a : gAll) a->refreshAll(); };
            owner.addAndMakeVisible (grid);
            refreshAll();
        }
        ~Impl() override { ctx.removeListener (this); gAll.erase (std::remove (gAll.begin(), gAll.end(), this), gAll.end()); }

        void applyPreset (int i, int idx)
        {
            auto& L = shapes (ctx);
            auto& ps = lfoPresets();
            if (idx >= (int) ps.size()) { L.points (i); L.commit (i, true); }
            else if (ps[(size_t) idx].wave >= 0)
            {
                L.reset (i);
                ctx.set (lfoWaveParam (i), (float) ps[(size_t) idx].wave);
                ctx.be.setStored ("njo.lfo", L.toVar());
            }
            else { L.setPoints (i, ps[(size_t) idx].pts); L.commit (i, true); }
            for (auto* a : gAll) a->refreshAll();
        }

        void paramChanged (int n, float) override
        {
            int i = ctx.selectedLfo, e = ctx.selectedEnv;
            if ((n >= envParam (e) && n < envParam (e) + 4) || n == 3100 + e || (n >= 7200 + 30 * e && n < 7230 + 30 * e)) { envCv.repaint(); if (n == 7200 + 30 * e) refreshAll(); }
            if (n >= env2::envId (e, 0) && n <= env2::envId (e, 15)) envCv.repaint();
            if (n == lfoWaveParam (i)) { lfoCv.repaint(); shape.repaint(); tableBtn.repaint(); }
            if (n >= lfo2::lfoId (i, 0) && n <= lfo2::lfoId (i, 15)) { lfoCv.repaint(); refreshAll(); }
            if (n == lfoSyncParam (i)) refreshAll();
            if (n == 3111 + i) lfoCv.repaint();
        }

        void refreshAll() override
        {
            int li = ctx.selectedLfo, ei = ctx.selectedEnv;
            for (int i = 0; i < 10; ++i)
            {
                lfoChips[i]->on = i == li; lfoChips[i]->repaint();
                envChips[i]->on = i == ei; envChips[i]->repaint();
                for (int k = 0; k < 4; ++k) { envKnobs[i * 4 + k]->setVisible (i == ei); envKnobs[i * 4 + k]->setAlpha (ctx.get (7200 + 30 * i) > 0.5f && k != 3 ? 0.3f : 1.0f); }
                envPol[i]->setVisible (full && i == ei); envLoop[i]->setVisible (i == ei && ctx.get (7200 + 30 * i) < 0.5f);
                for (int k = 0; k < 8; ++k) envX[i * 8 + k]->setVisible (i == ei);
                for (int k = 0; k < 5; ++k) lfoKnobs[i * 5 + k]->setVisible (i == li);
                modeBtn[i]->setVisible (i == li); syncBtn[i]->setVisible (i == li); lfoPol[i]->setVisible (full && i == li);
                divSel[i]->setVisible (i == li);
                keyBtn[i]->setVisible (i == li); intBtn[i]->setVisible (i == li);
                for (int k = 0; k < 9; ++k) lfoX[i * 9 + k]->setVisible (i == li);
                { bool key = ctx.get (lfo2::lfoId (i, 0)) > 0.5f; for (int kk = 6; kk < 9; ++kk) lfoX[i * 9 + kk]->setAlpha (key ? 1.0f : 0.35f);
                  lfoKnobs[i * 5]->setAlpha (key ? 0.35f : (ctx.get (lfoSyncParam (i)) > 0.5f ? 0.45f : 1.0f)); }
                bool sync = ctx.get (lfoSyncParam (i)) > 0.5f;
                divSel[i]->dimmed = ! sync; divSel[i]->repaint();
            }
            editTab.setVisible (juce::roundToInt (ctx.get (lfoWaveParam (li))) == LFO_TABLE);
            envCv.repaint(); lfoCv.repaint(); shape.repaint(); grid.repaint(); owner.repaint();
        }
    };

    ModEditors::ModEditors (Ctx& c) : impl (new Impl (c, *this)) {}
    ModEditors::~ModEditors() = default;

    void ModEditors::paintOverChildren (juce::Graphics& g)
    {
        if (! impl->fileHover) return;
        // a file is dragged over the LFO display: dashed frame and hint
        auto r = impl->lfoColRect.toFloat().reduced (1.0f);
        g.setColour (juce::Colours::black.withAlpha (0.45f)); g.fillRoundedRectangle (r, 3.0f);
        juce::Path p; p.addRoundedRectangle (r.reduced (3.0f), 3.0f);
        juce::Path d; const float dash[2] = { 6.0f, 4.0f };
        juce::PathStrokeType (2.0f).createDashedStroke (d, p, dash, 2);
        g.setColour (red); g.fillPath (d);
        g.setFont (impact (13.0f));
        g.drawText ("DROP A .WAV: WAVETABLE OF LFO " + juce::String (impl->ctx.selectedLfo + 1), r.toNearestInt(), juce::Justification::centred);
    }

    void ModEditors::paint (juce::Graphics& g)
    {
        if (impl->full)
        {
            paintCard (g, getLocalBounds().toFloat());
            g.setColour (red); g.setFont (impact (11.0f));
            g.drawText ("MODULATION MATRIX", 10, 4, 220, 16, juce::Justification::centredLeft);
        }
        g.setColour (dim.withAlpha (0.8f)); g.setFont (font (8.5f));
        g.drawText (juce::String (juce::CharPointer_UTF8 ("click: add point \xc2\xb7 drag: move \xc2\xb7 dbl-click point: delete \xc2\xb7 drag the diamond: curve")), impl->helpRect, juce::Justification::centredLeft, true);
        g.setFont (font (8.5f, true)); g.setColour (dim);
        g.drawText ("SHAPE", impl->shapeLabel, juce::Justification::topLeft);
        g.drawText ("ENV " + juce::String (impl->ctx.selectedEnv + 1), impl->envPolLbl, juce::Justification::centredLeft);
        g.drawText ("VELOCITY", impl->velPolLbl, juce::Justification::centredLeft);
        g.drawText ("LFO " + juce::String (impl->ctx.selectedLfo + 1), impl->lfoPolLbl, juce::Justification::centredLeft);
    }

    void ModEditors::setView (int v)
    {
        if (impl->view == v) return;
        impl->view = v; resized(); repaint();
    }

    bool ModEditors::isInterestedInFileDrag (const juce::StringArray& f)
    {
        if (impl->view == 1) return false;
        for (auto& n : f) if (n.endsWithIgnoreCase (".wav") || n.endsWithIgnoreCase (".aif") || n.endsWithIgnoreCase (".aiff") || n.endsWithIgnoreCase (".flac")) return true;
        return false;
    }

    void ModEditors::fileDragEnter (const juce::StringArray&, int x, int y) { impl->fileHover = impl->lfoColRect.contains (x, y); repaint(); }
    void ModEditors::fileDragMove (const juce::StringArray&, int x, int y)
    {
        bool h = impl->lfoColRect.contains (x, y);
        if (h != impl->fileHover) { impl->fileHover = h; repaint(); }
    }
    void ModEditors::fileDragExit (const juce::StringArray&) { impl->fileHover = false; repaint(); }

    void ModEditors::filesDropped (const juce::StringArray& files, int x, int y)
    {
        auto& I = *impl;
        I.fileHover = false; repaint();
        if (! I.lfoColRect.contains (x, y) || files.isEmpty()) return;
        int li = I.ctx.selectedLfo;
        if (! I.ctx.lfoTables) I.ctx.lfoTables = std::make_shared<LfoTables> (I.ctx);
        juce::String msg;
        bool ok = I.ctx.lfoTables->importFile (li, juce::File (files[0]), msg);
        if (ok) I.ctx.set (lfoWaveParam (li), (float) LFO_TABLE);
        I.ctx.status ("LFO " + juce::String (li + 1) + ": " + msg);
        I.refreshAll();
    }

    void ModEditors::resized()
    {
        auto& I = *impl;
        I.full = getHeight() > 230;
        auto b = getLocalBounds().reduced (10, I.full ? 6 : 2);
        if (I.full) b.removeFromTop (16);
        int W = b.getWidth(), gap = 10;
        int envW = (int) (W * 0.353f), ctlW = (int) (W * 0.235f), lfoW = W - envW - ctlW - 2 * gap;
        juce::Rectangle<int> envCol, lfoCol, ctlCol;
        if (I.view == 1)   // synth page, ENV tab: the envelopes get the whole width
            envCol = b;
        else if (I.view == 2)   // synth page, LFO tab: the display gets the room of the envelope column
        {
            lfoCol = b.removeFromLeft (W - ctlW - gap); b.removeFromLeft (gap);
            ctlCol = b;
        }
        else
        {
            envCol = b.removeFromLeft (envW); b.removeFromLeft (gap);
            lfoCol = b.removeFromLeft (lfoW); b.removeFromLeft (gap);
            ctlCol = b;
        }
        I.lfoColRect = lfoCol;

        // envelope column: chips (2 rows), canvas, knobs
        {
            auto c = envCol; const int ch = 18, cg = 3;
            int cw = (c.getWidth() - 8 * cg) / 9;
            auto row1 = c.removeFromTop (ch); c.removeFromTop (cg);
            auto row2 = c.removeFromTop (ch); c.removeFromTop (4);
            for (int i = 0; i < 9; ++i) I.envChips[i]->setBounds (row1.getX() + i * (cw + cg), row1.getY(), cw, ch);
            I.envChips[9]->setBounds (row2.getX(), row2.getY(), cw, ch);
            for (int k = 0; k < 3; ++k) I.miscChips[k]->setBounds (row2.getRight() - (3 - k) * cw - (2 - k) * cg, row2.getY(), cw, ch);
            auto knobs = c.removeFromBottom (46);
            c.removeFromBottom (3);
            {   // extras of the selected envelope (Delay, Hold, curves, Vel, Key, Level)
                auto kr = c.removeFromBottom (46); c.removeFromBottom (3);
                int kw = kr.getWidth() / 8;
                for (int i = 0; i < 10; ++i) for (int k = 0; k < 8; ++k) I.envX[i * 8 + k]->setBounds (kr.getX() + k * kw, kr.getY(), kw, kr.getHeight());
            }
            I.envPolLbl = I.velPolLbl = {}; I.velPol->setVisible (I.full);
            if (I.full)
            {   // polarity switches under the display: selected envelope | velocity (only on the full modulation page, not on the synth page)
                auto pr = c.removeFromBottom (20); c.removeFromBottom (3);
                const int lw = 52, half = (pr.getWidth() - 10) / 2;
                auto left = pr.removeFromLeft (half); pr.removeFromLeft (10);
                I.envPolLbl = left.removeFromLeft (lw); I.velPolLbl = pr.removeFromLeft (lw);
                for (int i = 0; i < 10; ++i) I.envPol[i]->setBounds (left);
                I.velPol->setBounds (pr);
            }
            I.envCv.setBounds (c);
            for (int i = 0; i < 10; ++i) I.envLoop[i]->setBounds (c.getX() + 8, c.getY() + 6, 84, 20);
            int kw = knobs.getWidth() / 4;
            for (int i = 0; i < 10; ++i) for (int k = 0; k < 4; ++k) I.envKnobs[i * 4 + k]->setBounds (knobs.getX() + k * kw, knobs.getY(), kw, knobs.getHeight());
        }
        // LFO column: chips, canvas, help line
        {
            auto c = lfoCol; const int ch = 18, cg = 3;
            int cw = (c.getWidth() - 9 * cg) / 10;
            auto row = c.removeFromTop (ch); c.removeFromTop (4);
            for (int i = 0; i < 10; ++i) I.lfoChips[i]->setBounds (row.getX() + i * (cw + cg), row.getY(), cw, ch);
            I.helpRect = c.removeFromBottom (12);
            I.lfoPolLbl = {};
            {   // polarity switch of the selected LFO under the display (full modulation page); the Key / Interp / Table buttons stay on both pages
                auto pr = c.removeFromBottom (20); c.removeFromBottom (3);
                if (I.full)
                {
                    I.lfoPolLbl = pr.removeFromLeft (52);
                    auto pb = pr.removeFromLeft (juce::jmin (pr.getWidth() / 3, 110)); pr.removeFromLeft (4);
                    for (int i = 0; i < 10; ++i) I.lfoPol[i]->setBounds (pb);
                }
                int bw = (pr.getWidth() - 8) / 3;
                auto kb = pr.removeFromLeft (bw); pr.removeFromLeft (4); auto ib = pr.removeFromLeft (bw); pr.removeFromLeft (4);
                for (int i = 0; i < 10; ++i) { I.keyBtn[i]->setBounds (kb); I.intBtn[i]->setBounds (ib); }
                I.tableBtn.setBounds (pr);
            }
            {   // extra knobs of the selected LFO
                auto kr = c.removeFromBottom (46); c.removeFromBottom (3);
                int kw = kr.getWidth() / 9;
                for (int i = 0; i < 10; ++i) for (int k = 0; k < 9; ++k) I.lfoX[i * 9 + k]->setBounds (kr.getX() + k * kw, kr.getY(), kw, kr.getHeight());
            }
            I.lfoCv.setBounds (c.withTrimmedBottom (2));
            I.editTab.setBounds (I.lfoCv.getRight() - 96, I.lfoCv.getY() + 6, 90, 20);
            I.formulaTab.setBounds (I.lfoCv.getRight() - 96 - 94, I.lfoCv.getY() + 6, 90, 20);
            I.vaultTab.setBounds (I.lfoCv.getRight() - 96 - 188, I.lfoCv.getY() + 6, 90, 20);
            if (I.tabEd) I.tabEd->setBounds (getLocalBounds());
            if (I.fmlEd) I.fmlEd->setBounds (getLocalBounds());
        }
        // control column
        {
            auto c = ctlCol; 
            auto top = c.removeFromTop (18); c.removeFromTop (4);
            I.grid.setBounds (top.removeFromRight (66)); top.removeFromRight (4); I.presetBtn.setBounds (top.removeFromRight (96));
            auto sh = c.removeFromTop (12 + 24);
            I.shape.setBounds (sh.withTrimmedTop (12));
            I.shapeLabel = sh.withHeight (12);
            c.removeFromTop (4);
            auto mr = c.removeFromTop (20);
            int half = mr.getWidth() * 3 / 5;
            auto ma = mr.removeFromLeft (half - 3); mr.removeFromLeft (3);
            c.removeFromTop (4);
            auto dr = c.removeFromTop (22).removeFromLeft ((int) (ctlCol.getWidth() * 0.45f));
            auto knobs = c.removeFromBottom (46);
            int kw = knobs.getWidth() / 5;
            for (int i = 0; i < 10; ++i)
            {
                I.modeBtn[i]->setBounds (ma); I.syncBtn[i]->setBounds (mr); I.divSel[i]->setBounds (dr);
                for (int k = 0; k < 5; ++k) I.lfoKnobs[i * 5 + k]->setBounds (knobs.getX() + k * kw, knobs.getY(), kw, knobs.getHeight());
            }
        }
        I.refreshAll();   // visibility of the polarity switches depends on the size
    }
}

namespace njo
{
    using namespace theme;

    namespace
    {
        FreqShapes& freqShapes (Ctx& c) { if (! c.freqShapes) c.freqShapes = std::make_shared<FreqShapes> (c); return *c.freqShapes; }
        const double kFrqAxis[] = { 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000 };
        const char* const kFrqAxisText[] = { "20", "50", "100", "200", "500", "1k", "2k", "5k", "10k", "20k" };
        std::vector<struct FreqRefresh*> gFrqAll;
        struct FreqRefresh { virtual ~FreqRefresh() = default; virtual void refreshAll() = 0; };
    }

    // ------------------------------------------------------------------ Freq curve canvas: frequency (log) over time
    struct FreqCanvas : juce::Component
    {
        Ctx& ctx; std::function<void()> changed;
        explicit FreqCanvas (Ctx& c) : ctx (c) {}
        static constexpr float padL = 34, padR = 10, padT = 10, padB = 18;
        float px (float x) const { return padL + x * (getWidth() - padL - padR); }
        float py (float y) const { return getHeight() - padB - y * (getHeight() - padT - padB); }
        float ix (float X) const { return (X - padL) / (getWidth() - padL - padR); }
        float iy (float Y) const { return (getHeight() - padB - Y) / (getHeight() - padT - padB); }
        int sel() const { return ctx.selectedFrq; }

        void paint (juce::Graphics& g) override
        {
            float W = (float) getWidth(), H = (float) getHeight();
            auto& P = freqShapes (ctx).points (sel());
            const float rate = ctx.get (frqParam (sel()));
            g.setColour (juce::Colour (0xff0b0404)); g.fillRoundedRectangle (getLocalBounds().toFloat(), 2.0f);
            g.setFont (font (9.0f));
            for (int k = 0; k < 10; ++k)
            {
                float y = std::floor (py ((float) (std::log (kFrqAxis[k] / 20.0) / std::log (1000.0)))) + 0.5f;
                g.setColour (juce::Colours::white.withAlpha (0.07f)); g.drawHorizontalLine ((int) y, padL, W - padR);
                g.setColour (juce::Colours::white.withAlpha (0.45f));
                g.drawText (kFrqAxisText[k], juce::Rectangle<float> (0, y - 6, padL - 4, 12).toNearestInt(), juce::Justification::centredRight);
            }
            for (int k = 1; k <= 5; ++k)
            {
                float x = std::floor (px (k / 6.0f)) + 0.5f, ms = rate * k / 6.0f;
                g.setColour (juce::Colours::white.withAlpha (0.07f)); g.drawVerticalLine ((int) x, padT, H - padB);
                g.setColour (juce::Colours::white.withAlpha (0.45f));
                g.drawText (ms >= 1000 ? juce::String (ms / 1000, 1) + " s" : juce::String (juce::roundToInt (ms)) + " ms",
                            juce::Rectangle<float> (x - 30, H - 14, 60, 12).toNearestInt(), juce::Justification::centred);
            }
            juce::Path line;
            for (int k = 0; k <= 400; ++k) { float p = k / 400.0f, y = LfoShapes::sampleAt (P, p); if (k == 0) line.startNewSubPath (px (p), py (y)); else line.lineTo (px (p), py (y)); }
            juce::Path fill (line); fill.lineTo (px (1), py (0)); fill.lineTo (px (0), py (0)); fill.closeSubPath();
            g.setColour (juce::Colour::fromFloatRGBA (1, 0.35f, 0.24f, 0.16f)); g.fillPath (fill);
            g.setColour (juce::Colour (0xffff594e)); g.strokePath (line, juce::PathStrokeType (2.0f));
            for (size_t k = 0; k + 1 < P.size(); ++k)
            {
                auto& a = P[k]; auto& b = P[k + 1];
                if (b.x - a.x < 0.02f) continue;
                auto e = juce::Rectangle<float> (7, 7).withCentre ({ px ((a.x + b.x) / 2), py (LfoShapes::curve (a.y, b.y, a.c, 0.5f)) });
                g.setColour (juce::Colour (0xff2a1110)); g.fillEllipse (e);
                g.setColour (juce::Colour (0xffffa59e)); g.drawEllipse (e, 1.2f);
            }
            for (auto& q : P)
            {
                auto e = juce::Rectangle<float> (10, 10).withCentre ({ px (q.x), py (q.y) });
                g.setColour (juce::Colour (0xffff7369)); g.fillEllipse (e);
                g.setColour (juce::Colour (0xffffd9cf)); g.drawEllipse (e, 1.5f);
            }
        }

        struct Hit { int kind = 0, k = 0; };   // 1 point, 2 curve handle
        Hit hit (const std::vector<LfoPoint>& P, float X, float Y) const
        {
            for (size_t k = 0; k < P.size(); ++k) if (std::hypot (px (P[k].x) - X, py (P[k].y) - Y) < 11) return { 1, (int) k };
            for (size_t k = 0; k + 1 < P.size(); ++k)
            {
                auto& a = P[k]; auto& b = P[k + 1];
                if (b.x - a.x < 0.02f) continue;
                if (std::hypot (px ((a.x + b.x) / 2) - X, py (LfoShapes::curve (a.y, b.y, a.c, 0.5f)) - Y) < 10) return { 2, (int) k };
            }
            return {};
        }
        Hit dragHit; float y0 = 0, c0 = 0; bool dragging = false;
        void commit (bool final) { freqShapes (ctx).commit (sel(), final); if (changed) changed(); }

        void mouseDown (const juce::MouseEvent& e) override
        {
            auto& P = freqShapes (ctx).points (sel());
            float X = e.position.x, Y = e.position.y;
            auto h = hit (P, X, Y);
            if (h.kind == 0)
            {
                float x = juce::jlimit (0.004f, 0.996f, ix (X)), y = juce::jlimit (0.0f, 1.0f, iy (Y));
                size_t k = 0; while (k < P.size() && P[k].x < x) ++k;
                if (k == 0 || k >= P.size()) return;
                P.insert (P.begin() + (long) k, { x, y, 0.0f });
                h = { 1, (int) k };
                commit (false);
            }
            dragHit = h; y0 = Y; c0 = h.kind == 2 ? P[(size_t) h.k].c : 0.0f; dragging = true;
        }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (! dragging) return;
            auto& P = freqShapes (ctx).points (sel());
            float X = e.position.x, Y = e.position.y;
            if (dragHit.kind == 1)
            {
                auto& q = P[(size_t) dragHit.k];
                q.y = juce::jlimit (0.0f, 1.0f, iy (Y));
                if (dragHit.k > 0 && dragHit.k < (int) P.size() - 1)
                    q.x = juce::jmax (P[(size_t) dragHit.k - 1].x + 0.002f, juce::jmin (P[(size_t) dragHit.k + 1].x - 0.002f, ix (X)));
            }
            else
            {
                auto& a = P[(size_t) dragHit.k]; auto& b = P[(size_t) dragHit.k + 1];
                float dir = b.y > a.y ? 1.0f : (b.y < a.y ? -1.0f : 1.0f);
                a.c = juce::jlimit (-1.0f, 1.0f, c0 + (Y - y0) / 70.0f * dir);
            }
            commit (false);
        }
        void mouseUp (const juce::MouseEvent&) override { if (dragging) { dragging = false; commit (true); } }
        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            auto& P = freqShapes (ctx).points (sel());
            auto h = hit (P, e.position.x, e.position.y);
            if (h.kind == 1 && h.k > 0 && h.k < (int) P.size() - 1) P.erase (P.begin() + h.k);
            else if (h.kind == 2) P[(size_t) h.k].c = 0;
            else return;
            commit (true);
        }
    };

    struct FreqEditor::Impl : Ctx::Listener, FreqRefresh
    {
        Ctx& ctx; FreqEditor& owner;
        juce::OwnedArray<SourceChip> chips;
        FreqCanvas cv;
        juce::OwnedArray<ParamWidget> knobs, retrig, loop;
        bool full = false; juce::Rectangle<int> helpRect, btnLabels[2];

        Impl (Ctx& c, FreqEditor& o) : ctx (c), owner (o), cv (c)
        {
            ctx.addListener (this); gFrqAll.push_back (this);
            freqShapes (ctx);
            cv.changed = [] { for (auto* a : gFrqAll) a->refreshAll(); };
            for (int i = 0; i < 10; ++i)
            {
                auto* ch = chips.add (new SourceChip (24 + i)); ch->onClick = [this, i] { ctx.selectedFrq = i; for (auto* a : gFrqAll) a->refreshAll(); };
                owner.addAndMakeVisible (ch);
                for (int k = 0; k < 2; ++k) { auto* w = knobs.add (makeWidget (ctx, frqParam (i) + k, true).release()); w->setLook (true); owner.addChildComponent (w); }
                auto* r = static_cast<ButtonsWidget*> (retrig.add (makeWidget (ctx, frqParam (i) + 2, false).release())); r->setShowLabel (false); owner.addChildComponent (r);
                auto* l = static_cast<ButtonsWidget*> (loop.add (makeWidget (ctx, frqParam (i) + 3, false).release())); l->setShowLabel (false); owner.addChildComponent (l);
            }
            owner.addAndMakeVisible (cv);
            refreshAll();
        }
        ~Impl() override { ctx.removeListener (this); gFrqAll.erase (std::remove (gFrqAll.begin(), gFrqAll.end(), this), gFrqAll.end()); }

        void paramChanged (int n, float) override { if (n == frqParam (ctx.selectedFrq)) cv.repaint(); }

        void refreshAll() override
        {
            int s = ctx.selectedFrq;
            for (int i = 0; i < 10; ++i)
            {
                chips[i]->on = i == s; chips[i]->repaint();
                knobs[i * 2]->setVisible (i == s); knobs[i * 2 + 1]->setVisible (i == s);
                retrig[i]->setVisible (i == s); loop[i]->setVisible (i == s);
            }
            cv.repaint();
        }
    };

    FreqEditor::FreqEditor (Ctx& c) : impl (new Impl (c, *this)) {}
    FreqEditor::~FreqEditor() = default;

    void FreqEditor::paint (juce::Graphics& g)
    {
        auto& I = *impl;
        if (I.full)
        {
            paintCard (g, getLocalBounds().toFloat());
            g.setColour (red); g.setFont (impact (11.0f));
            g.drawText ("FREQUENCY MODULATORS", 10, 4, 260, 16, juce::Justification::centredLeft);
        }
        g.setColour (dim.withAlpha (0.8f)); g.setFont (font (8.5f));
        g.drawText (juce::String (juce::CharPointer_UTF8 ("click: add point \xc2\xb7 drag: move \xc2\xb7 dbl-click point: delete \xc2\xb7 drag the diamond: curve")), I.helpRect, juce::Justification::centredLeft, true);
        g.setFont (font (8.5f, true)); g.setColour (dim);
        g.drawText ("RETRIG", I.btnLabels[0], juce::Justification::topLeft);
        g.drawText ("LOOP", I.btnLabels[1], juce::Justification::topLeft);
        if (! I.full)
        {
            g.setColour (srcColour (24).withAlpha (0.8f));
            g.drawText ("only onto the cutoff and Frequency knobs", getLocalBounds().reduced (10, 4).removeFromTop (18).removeFromRight (230), juce::Justification::centredRight, true);
        }
    }

    void FreqEditor::resized()
    {
        auto& I = *impl;
        I.full = getHeight() > 230;
        auto b = getLocalBounds().reduced (10, I.full ? 6 : 2);
        if (I.full) b.removeFromTop (16);
        const int ch = 18, cg = 3;
        auto row = b.removeFromTop (ch); b.removeFromTop (4);
        int cw = juce::jmin (60, (juce::jmin (row.getWidth(), 640) - 9 * cg) / 10);
        for (int i = 0; i < 10; ++i) I.chips[i]->setBounds (row.getX() + i * (cw + cg), row.getY(), cw, ch);
        auto right = b.removeFromRight (230); b.removeFromRight (10);
        I.helpRect = b.removeFromBottom (12);
        I.cv.setBounds (b.withTrimmedBottom (2));
        // right column: Retrig / Loop and the two knobs
        auto c = right;
        auto lab = c.removeFromTop (12); I.btnLabels[0] = lab.removeFromLeft (lab.getWidth() / 2); I.btnLabels[1] = lab;
        auto br = c.removeFromTop (20);
        auto ra = br.removeFromLeft (br.getWidth() / 2 - 3); br.removeFromLeft (3);
        c.removeFromTop (6);
        auto knobs = c.removeFromBottom (juce::jmin (c.getHeight(), 60));
        int kw = knobs.getWidth() / 2;
        for (int i = 0; i < 10; ++i)
        {
            I.retrig[i]->setBounds (ra); I.loop[i]->setBounds (br);
            for (int k = 0; k < 2; ++k) I.knobs[i * 2 + k]->setBounds (knobs.getX() + k * kw, knobs.getY(), kw, knobs.getHeight());
        }
    }

    // ------------------------------------------------------------------ random modulators (RND 1..10 = sources 23, 44..52)
    struct RndRefresh { virtual ~RndRefresh() = default; virtual void refreshAll() = 0; };
    static std::vector<RndRefresh*> gRndAll;
    static int rndBase (int r) { return 7500 + 8 * r; }
    static int rndSrc (int r) { return r == 0 ? 23 : 43 + r; }

    // illustrative preview of the selected RND: a few values drawn with the same rules as the DSP (mode, distribution, smooth, polarity)
    struct RndCanvas : juce::Component
    {
        Ctx& ctx; explicit RndCanvas (Ctx& c) : ctx (c) {}
        static float draw (std::mt19937& g, int dist)
        {
            std::uniform_real_distribution<float> u (-1.0f, 1.0f);
            float a = u (g);
            if (dist == 1) a = juce::jlimit (-1.0f, 1.0f, (a + u (g) + u (g)) * 0.6667f);
            else if (dist == 2) a = a >= 0 ? 1.0f : -1.0f;
            else if (dist == 3) a = std::floor (a * 2.0f + 0.5f) * 0.5f;
            return a;
        }
        void paint (juce::Graphics& g) override
        {
            const int r = ctx.selectedRnd, b = rndBase (r);
            const int mode = juce::roundToInt (ctx.get (b)), dist = juce::roundToInt (ctx.get (b + 5)), seed = juce::roundToInt (ctx.get (b + 7));
            const bool uni = ctx.get (b + 6) > 0.5f; const float sm = ctx.get (b + 4);
            auto bnd = getLocalBounds().toFloat(); float W = bnd.getWidth(), H = bnd.getHeight(), pad = 12;
            g.setColour (juce::Colour (0xff0b0404)); g.fillRoundedRectangle (bnd, 2.0f);
            auto Y = [&] (float v) { float n = uni ? v * 0.5f + 0.5f : (v + 1) * 0.5f; return H - pad - n * (H - 2 * pad); };
            g.setColour (juce::Colours::white.withAlpha (0.08f));
            for (int k = 0; k <= 4; ++k) g.drawHorizontalLine ((int) (pad + k * (H - 2 * pad) / 4), pad, W - pad);
            if (! uni) { g.setColour (juce::Colours::white.withAlpha (0.2f)); g.drawHorizontalLine ((int) Y (0), pad, W - pad); }
            std::mt19937 gen (seed > 0 ? (unsigned) seed * 7919u + (unsigned) r : 12345u + (unsigned) r * 31u);
            const int steps = 14, per = 24; const int total = steps * per;
            std::vector<float> v ((size_t) total);
            float prev = draw (gen, dist), tgt = prev, cur = prev;
            for (int i = 0; i < total; ++i)
            {
                float ph = (float) (i % per) / per;
                if (i > 0 && i % per == 0 && mode != 0) { prev = tgt; tgt = mode == 3 ? juce::jlimit (-1.0f, 1.0f, tgt + draw (gen, dist) * 0.35f) : draw (gen, dist); }
                float target = mode == 0 ? prev : (mode == 2 ? prev + (tgt - prev) * ph * ph * (3 - 2 * ph) : tgt);
                cur = sm <= 0.001f ? target : cur + (target - cur) * juce::jlimit (0.0f, 1.0f, 1.0f / (1.0f + sm * sm * 90.0f));
                v[(size_t) i] = cur;
            }
            juce::Path p;
            for (int i = 0; i < total; ++i) { float x = pad + (float) i / (total - 1) * (W - 2 * pad), y = Y (v[(size_t) i]); if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y); }
            juce::Path f (p); f.lineTo (W - pad, Y (0)); f.lineTo (pad, Y (0)); f.closeSubPath();
            g.setColour (srcColour (23).withAlpha (0.14f)); g.fillPath (f);
            g.setColour (srcColour (23)); g.strokePath (p, juce::PathStrokeType (2.0f));
            g.setColour (juce::Colours::white.withAlpha (0.4f)); g.setFont (font (8.5f, true));
            g.drawText (uni ? "1" : "+1", (int) W - 28, (int) pad - 4, 22, 11, juce::Justification::centredRight);
            g.drawText (uni ? "0" : "-1", (int) W - 28, (int) (H - pad) - 8, 22, 11, juce::Justification::centredRight);
            g.setColour (juce::Colours::white.withAlpha (0.35f)); g.setFont (font (9.0f));
            g.drawText (mode == 0 ? "one value per note" : "preview of the value course", 14, 4, 220, 12, juce::Justification::centredLeft);
        }
    };

    struct RndEditor::Impl : Ctx::Listener, RndRefresh
    {
        Ctx& ctx; RndEditor& owner;
        juce::OwnedArray<SourceChip> chips;
        RndCanvas cv;
        juce::OwnedArray<ParamWidget> mode, dist, pol, sync, knobs;   // knobs: Rate, Smooth, Seed
        juce::OwnedArray<MiniSelect> divSel;
        juce::Rectangle<int> labels[4];

        Impl (Ctx& c, RndEditor& o) : ctx (c), owner (o), cv (c)
        {
            ctx.addListener (this); gRndAll.push_back (this);
            for (int i = 0; i < 10; ++i)
            {
                const int b = rndBase (i);
                auto* ch = chips.add (new SourceChip (rndSrc (i))); ch->onClick = [this, i] { ctx.selectedRnd = i; for (auto* a : gRndAll) a->refreshAll(); };
                owner.addAndMakeVisible (ch);
                auto btn = [&] (juce::OwnedArray<ParamWidget>& arr, int num) { auto* w = static_cast<ButtonsWidget*> (arr.add (makeWidget (ctx, num, false).release())); w->setShowLabel (false); owner.addChildComponent (w); };
                for (auto pr : { std::pair<juce::OwnedArray<ParamWidget>*, int> { &mode, b }, { &dist, b + 5 }, { &sync, b + 2 }, { &pol, b + 6 } }) { auto* w = pr.first->add (makeWidget (ctx, pr.second, false).release()); owner.addChildComponent (w); }
                for (int k : { b + 1, b + 4, b + 7 }) { auto* w = knobs.add (makeWidget (ctx, k, true).release()); w->setLook (true); owner.addChildComponent (w); }
                auto* d = divSel.add (new MiniSelect());
                int dp = b + 3; d->names = syncDivs();
                d->getIndex = [this, dp] { return juce::roundToInt (ctx.get (dp)); };
                d->setIndex = [this, dp] (int v) { ctx.begin (dp); ctx.set (dp, (float) v); ctx.end (dp); };
                owner.addChildComponent (d);
            }
            owner.addAndMakeVisible (cv);
            refreshAll();
        }
        ~Impl() override { ctx.removeListener (this); gRndAll.erase (std::remove (gRndAll.begin(), gRndAll.end(), this), gRndAll.end()); }

        void paramChanged (int n, float) override
        {
            if (n >= 7500 && n < 7580) { cv.repaint(); if (n - rndBase (ctx.selectedRnd) == 2) refreshAll(); }
        }

        void refreshAll() override
        {
            int s = ctx.selectedRnd;
            for (int i = 0; i < 10; ++i)
            {
                chips[i]->on = i == s; chips[i]->repaint();
                mode[i]->setVisible (i == s); sync[i]->setVisible (i == s); dist[i]->setVisible (i == s); pol[i]->setVisible (i == s); divSel[i]->setVisible (i == s);
                const bool sy = ctx.get (rndBase (i) + 2) > 0.5f, note = ctx.get (rndBase (i)) < 0.5f;
                divSel[i]->dimmed = ! sy; divSel[i]->repaint();
                for (int k = 0; k < 3; ++k) knobs[i * 3 + k]->setVisible (i == s);
                knobs[i * 3]->setAlpha (note || sy ? 0.4f : 1.0f);
                knobs[i * 3 + 1]->setAlpha (note ? 0.4f : 1.0f);
            }
            cv.repaint(); owner.repaint();
        }
    };

    RndEditor::RndEditor (Ctx& c) : impl (new Impl (c, *this)) {}
    RndEditor::~RndEditor() = default;

    void RndEditor::paint (juce::Graphics& g)
    {
        auto& I = *impl;
        paintCard (g, getLocalBounds().toFloat());
        g.setColour (red); g.setFont (impact (11.0f));
        g.drawText ("RANDOM MODULATORS", 10, 4, 260, 16, juce::Justification::centredLeft);
        g.setFont (font (8.5f, true)); g.setColour (dim);

        g.setColour (dim.withAlpha (0.8f)); g.setFont (font (8.5f));
        g.drawText ("Note: one value per note  |  S&H: new value every step  |  Glide: smooth between values  |  Walk: small random steps  |  Seed 1-16: same sequence every note",
                    10, getHeight() - 16, getWidth() - 250, 12, juce::Justification::centredLeft, true);
    }

    void RndEditor::resized()
    {
        auto& I = *impl;
        auto b = getLocalBounds().reduced (10, 6); b.removeFromTop (16);
        const int ch = 18, cg = 3;
        auto row = b.removeFromTop (ch); b.removeFromTop (4);
        int cw = juce::jmin (60, (juce::jmin (row.getWidth(), 640) - 9 * cg) / 10);
        for (int i = 0; i < 10; ++i) I.chips[i]->setBounds (row.getX() + i * (cw + cg), row.getY(), cw, ch);
        auto right = b.removeFromRight (230); b.removeFromRight (10);
        b.removeFromBottom (14);
        I.cv.setBounds (b);
        auto c = right;
        auto place = [&] (int labelIdx, juce::OwnedArray<ParamWidget>& arr, bool selfLabelled)
        {
            juce::Rectangle<int> r;
            if (selfLabelled) r = c.removeFromTop (34); else { I.labels[labelIdx] = c.removeFromTop (12); r = c.removeFromTop (20); }
            c.removeFromTop (4);
            for (auto* w : arr) w->setBounds (r);
        };
        place (0, I.mode, true); place (1, I.dist, true); place (2, I.pol, true);
        auto sr = c.removeFromTop (34); c.removeFromTop (4);
        auto sa = sr.removeFromLeft (sr.getWidth() / 2 - 3); sr.removeFromLeft (3);
        for (auto* w : I.sync) w->setBounds (sa);
        for (auto* d : I.divSel) d->setBounds (sr.withTrimmedTop (14));
        auto knobs = c.removeFromBottom (juce::jmin (c.getHeight(), 60));
        int kw = knobs.getWidth() / 3;
        for (int i = 0; i < 10; ++i) for (int k = 0; k < 3; ++k) I.knobs[i * 3 + k]->setBounds (knobs.getX() + k * kw, knobs.getY(), kw, knobs.getHeight());
    }

    // ------------------------------------------------------------------ step sequencer
    struct SeqRefresh { virtual ~SeqRefresh() = default; virtual void refreshAll() = 0; };
    static std::vector<SeqRefresh*> gSeqAll;

    // value of a step shape at phase ph (0..1), the same curves as the DSP (seqShapeVal)
    static float seqShapeAt (int sh, float ph)
    {
        switch (sh)
        {
            case 1: return 1.0f - ph;
            case 2: return ph;
            case 3: return 1.0f - std::abs (2.0f * ph - 1.0f);
            case 4: return std::sin (juce::MathConstants<float>::pi * ph);
            case 5: return ph < 0.5f ? 1.0f : 0.0f;
            case 6: return ph < 0.25f ? 1.0f : 0.0f;
            case 7: return std::exp (-4.0f * ph);
            default: return 1.0f;
        }
    }

    struct SeqCanvas : juce::Component
    {
        Ctx& ctx; int lastStep = -1; bool dragging = false;
        explicit SeqCanvas (Ctx& c) : ctx (c) {}
        int lenOf() const { return juce::jlimit (1, 16, juce::roundToInt (ctx.get (seqParam (ctx.selectedSeq, 16)))); }
        static constexpr float iconH = 20.0f;
        juce::Rectangle<float> area() const { return getLocalBounds().toFloat().reduced (4.0f, 4.0f).withTrimmedBottom (iconH + 3.0f); }
        juce::Rectangle<float> iconRow() const { auto r = getLocalBounds().toFloat().reduced (4.0f, 4.0f); return r.removeFromBottom (iconH); }
        void paint (juce::Graphics& g) override
        {
            auto a = area(); int m = ctx.selectedSeq, len = lenOf();
            bool hold = ctx.get (seqParam (m, 26)) > 0.5f; int loopS = juce::jlimit (1, 16, juce::roundToInt (ctx.get (seqParam (m, 25)))) - 1;
            bool bip = ctx.get (seqParam (m, 23)) > 0.5f;
            auto col = srcColour (34 + m);
            g.setColour (juce::Colour (0xff0c0d0e)); g.fillRoundedRectangle (getLocalBounds().toFloat(), 4.0f);
            float sw = a.getWidth() / 16.0f;
            if (bip) { g.setColour (dim.withAlpha (0.5f)); g.drawHorizontalLine ((int) a.getCentreY(), a.getX(), a.getRight()); }
            int head = ctx.be.seqStepPos[m];
            for (int k = 0; k < 16; ++k)
            {
                float v = ctx.get (seqParam (m, k));
                auto cell = juce::Rectangle<float> (a.getX() + k * sw + 1.5f, a.getY(), sw - 3.0f, a.getHeight());
                bool act = k < len;
                g.setColour (juce::Colour (act ? 0xff1a1c1d : 0xff121314)); g.fillRoundedRectangle (cell, 2.0f);
                float y = cell.getBottom() - v * cell.getHeight();
                juce::Rectangle<float> bar = bip ? juce::Rectangle<float> (cell.getX(), juce::jmin (y, cell.getCentreY()), cell.getWidth(), std::abs (y - cell.getCentreY()))
                                                 : juce::Rectangle<float> (cell.getX(), y, cell.getWidth(), cell.getBottom() - y);
                int sh = hold ? 0 : juce::jlimit (0, 7, juce::roundToInt (ctx.get (seqShapeParam (m, k))));
                g.setColour (col.withAlpha (act ? (sh ? 0.38f : 0.95f) : 0.25f)); g.fillRoundedRectangle (bar.withHeight (juce::jmax (bar.getHeight(), 2.0f)), 2.0f);
                if (sh && act)   // the shape of the step over its length, scaled by its level
                {
                    juce::Path sp; float zero = bip ? 0.5f : 0.0f;
                    for (int i = 0; i <= 16; ++i)
                    {
                        float ph = (float) i / 16.0f, val = zero + (v - zero) * seqShapeAt (sh, ph);
                        float px = cell.getX() + cell.getWidth() * ph, py = cell.getBottom() - val * cell.getHeight();
                        if (i == 0) sp.startNewSubPath (px, py); else sp.lineTo (px, py);
                    }
                    g.setColour (col.brighter (0.5f)); g.strokePath (sp, juce::PathStrokeType (1.6f));
                }
                g.setColour (dim.withAlpha (act ? 0.9f : 0.4f)); g.setFont (font (8.0f));
                g.drawText (juce::String (k + 1), cell.toNearestInt().removeFromTop (10), juce::Justification::centred);
                if (k == head && act)   // playhead
                {
                    g.setColour (col.withAlpha (0.18f)); g.fillRoundedRectangle (cell, 2.0f);
                    g.setColour (juce::Colours::white.withAlpha (0.9f)); g.drawRoundedRectangle (cell, 2.0f, 1.4f);
                }
            }
            // loop start marker
            { float lx = a.getX() + (float) loopS * sw + 1.5f; g.setColour (juce::Colours::white.withAlpha (loopS > 0 ? 0.55f : 0.0f)); g.fillRect (lx, a.getY(), 1.5f, a.getHeight()); }
            // icon row: the wave shape of every step (click = next, right click = previous)
            auto ir = iconRow();
            for (int k = 0; k < 16; ++k)
            {
                auto c = juce::Rectangle<float> (ir.getX() + k * sw + 1.5f, ir.getY(), sw - 3.0f, ir.getHeight());
                bool act = k < len; int sh = juce::jlimit (0, 7, juce::roundToInt (ctx.get (seqShapeParam (m, k))));
                g.setColour (juce::Colour (act ? 0xff1a1c1d : 0xff121314)); g.fillRoundedRectangle (c, 2.0f);
                juce::Path ip; auto in = c.reduced (4.0f, 4.0f);
                for (int i = 0; i <= 12; ++i)
                {
                    float ph = (float) i / 12.0f, vv = seqShapeAt (sh, ph);
                    float px = in.getX() + in.getWidth() * ph, py = in.getBottom() - vv * in.getHeight();
                    if (i == 0) ip.startNewSubPath (px, py); else ip.lineTo (px, py);
                }
                g.setColour ((hold ? dim : col).withAlpha (act ? (sh ? 1.0f : 0.55f) : 0.3f)); g.strokePath (ip, juce::PathStrokeType (1.3f));
            }
        }
        void setFromMouse (const juce::MouseEvent& e)
        {
            auto a = area(); int m = ctx.selectedSeq;
            int k = juce::jlimit (0, 15, (int) ((e.position.x - a.getX()) / (a.getWidth() / 16.0f)));
            float v = juce::jlimit (0.0f, 1.0f, 1.0f - (e.position.y - a.getY()) / a.getHeight());
            if (e.mods.isShiftDown()) v = std::round (v * 16.0f) / 16.0f;   // shift: snap to 1/16
            if (k != lastStep && lastStep >= 0) ctx.end (seqParam (m, lastStep));
            if (k != lastStep) ctx.begin (seqParam (m, k));
            lastStep = k; ctx.set (seqParam (m, k), v); repaint();
        }
        void mouseDown (const juce::MouseEvent& e) override
        {
            if (iconRow().expanded (0.0f, 3.0f).contains (e.position))   // wave shape of a step
            {
                auto a = area(); int m = ctx.selectedSeq;
                int k = juce::jlimit (0, 15, (int) ((e.position.x - a.getX()) / (a.getWidth() / 16.0f)));
                int id = seqShapeParam (m, k), cur = juce::roundToInt (ctx.get (id));
                int nx = (cur + (e.mods.isRightButtonDown() ? 7 : 1)) % 8;
                ctx.begin (id); ctx.set (id, (float) nx); ctx.end (id); repaint();
                dragging = false; return;
            }
            dragging = true; lastStep = -1; setFromMouse (e);
        }
        void mouseDrag (const juce::MouseEvent& e) override { if (dragging) setFromMouse (e); }
        void mouseUp (const juce::MouseEvent&) override { if (lastStep >= 0) ctx.end (seqParam (ctx.selectedSeq, lastStep)); lastStep = -1; dragging = false; }
        void mouseDoubleClick (const juce::MouseEvent& e) override   // double-click: reset the step to the middle
        {
            auto a = area(); int k = juce::jlimit (0, 15, (int) ((e.position.x - a.getX()) / (a.getWidth() / 16.0f)));
            int id = seqParam (ctx.selectedSeq, k); ctx.begin (id); ctx.set (id, 0.5f); ctx.end (id); repaint();
        }
    };

    struct SeqEditor::Impl : Ctx::Listener, SeqRefresh, private juce::Timer
    {
        static constexpr int NW = 11;   // widgets per sequencer
        int lastHead[10]; int monSent = -1;
        Ctx& ctx; SeqEditor& owner;
        juce::OwnedArray<SourceChip> chips;
        SeqCanvas cv;
        // per sequencer: [0..2] buttons (Sync, Retrig, Polarity), [3..4] selects (Direction, Division), [5..7] knobs (Rate, Glide, Length)
        juce::OwnedArray<ParamWidget> w;
        std::unique_ptr<ParamWidget> keyStart;   // global: sequencers run only while a note sounds
        juce::TextButton presetBtn { "PRESETS" };
        void applyPreset (const njo::seqpre::Preset& p)
        {
            const int m = ctx.selectedSeq;
            auto put = [this] (int id, float v) { ctx.begin (id); ctx.set (id, v); ctx.end (id); };
            for (int k = 0; k < 16; ++k) { put (seqParam (m, k), p.v[(size_t) k]); put (seqShapeParam (m, k), (float) p.shape[(size_t) k]); }
            put (seqParam (m, 16), (float) p.len);
            if (p.dir >= 0) put (seqParam (m, 21), (float) p.dir);
            if (p.bipolar >= 0) put (seqParam (m, 23), (float) p.bipolar);
            if (p.glide >= 0) put (seqParam (m, 20), (float) p.glide);
        }
        void showPresets()
        {
            static const auto L = njo::seqpre::all();
            const int m = ctx.selectedSeq; njo::pbrowse::ParamSourceSpec sp; sp.key = "seq"; sp.title = "Sequencer presets"; sp.subdir = "SeqPresets"; sp.ext = "nseq"; sp.defaultName = "My sequence"; sp.root = ctx.be.rootFolder();
            for (size_t i = 0; i < L.size(); ++i) sp.factory.push_back ({ "f:" + juce::String ((int) i), L[i].name, L[i].group, false });
            sp.applyFactory = [this, m] (int n) { auto keep = ctx.selectedSeq; ctx.selectedSeq = m; applyPreset (L[(size_t) n]); ctx.selectedSeq = keep; };
            sp.ids = [m] { std::vector<int> v; for (int k = 0; k < 16; ++k) { v.push_back (seqParam (m, k)); v.push_back (seqShapeParam (m, k)); } for (int k : { 16, 20, 21, 23 }) v.push_back (seqParam (m, k)); return v; };
            sp.get = [this] (int id) { return ctx.get (id); };
            sp.set = [this] (int id, float v) { ctx.begin (id); ctx.set (id, v); ctx.end (id); };
            njo::pbrowse::open (owner, njo::pbrowse::makeParamSource (sp));
        }
        bool full = false; juce::Rectangle<int> helpRect;

        Impl (Ctx& c, SeqEditor& o) : ctx (c), owner (o), cv (c)
        {
            ctx.addListener (this); gSeqAll.push_back (this);
            const int ids[NW] = { 18, 22, 23, 26, 21, 19, 24, 17, 20, 16, 25 };   // Sync, Retrig, Polarity, Hold | Direction, Division, Time | Rate, Glide, Length, Loop
            const bool knob[NW] = { false, false, false, false, false, false, false, true, true, true, true };
            for (int i = 0; i < 10; ++i)
            {
                auto* ch = chips.add (new SourceChip (34 + i)); ch->onClick = [this, i] { ctx.selectedSeq = i; for (auto* a : gSeqAll) a->refreshAll(); };
                owner.addAndMakeVisible (ch);
                for (int k = 0; k < NW; ++k)
                {
                    auto* x = w.add (makeWidget (ctx, seqParam (i, ids[k]), knob[k]).release());
                    if (knob[k]) x->setLook (true);
                    owner.addChildComponent (x);
                }
            }
            keyStart = makeWidget (ctx, 3929, false); owner.addAndMakeVisible (*keyStart);
            presetBtn.onClick = [this] { showPresets(); }; owner.addAndMakeVisible (presetBtn);
            owner.addAndMakeVisible (cv);
            for (int& h : lastHead) h = -2;
            startTimerHz (30);   // playhead
            refreshAll();
        }
        void timerCallback() override
        {
            int m = ctx.selectedSeq;
            int want = owner.isShowing() ? m + 1 : 0;   // the DSP only runs/reports the sequencer the editor shows
            if (want != monSent) { monSent = want; ctx.be.setParam (3928, (float) want); }
            if (owner.isShowing() && ctx.be.seqStepPos[m] != lastHead[m]) { lastHead[m] = ctx.be.seqStepPos[m]; cv.repaint(); }
        }
        ~Impl() override { stopTimer(); if (monSent > 0) ctx.be.setParam (3928, 0.0f); ctx.removeListener (this); gSeqAll.erase (std::remove (gSeqAll.begin(), gSeqAll.end(), this), gSeqAll.end()); }

        void paramChanged (int n, float) override
        {
            int b = seqParam (ctx.selectedSeq, 0);
            if ((n >= b && n < b + 32) || (n >= seqShapeParam (ctx.selectedSeq, 0) && n < seqShapeParam (ctx.selectedSeq, 0) + 16)) cv.repaint();
        }
        void refreshAll() override
        {
            int s = ctx.selectedSeq;
            for (int i = 0; i < 10; ++i)
            {
                chips[i]->on = i == s; chips[i]->repaint();
                for (int k = 0; k < NW; ++k) w[i * NW + k]->setVisible (i == s);
            }
            cv.repaint();
        }
    };

    SeqEditor::SeqEditor (Ctx& c) : impl (new Impl (c, *this)) {}
    SeqEditor::~SeqEditor() = default;

    void SeqEditor::paint (juce::Graphics& g)
    {
        auto& I = *impl;
        if (I.full)
        {
            paintCard (g, getLocalBounds().toFloat());
            g.setColour (red); g.setFont (impact (11.0f));
            g.drawText ("STEP SEQUENCERS", 10, 4, 260, 16, juce::Justification::centredLeft);
        }
        g.setColour (dim.withAlpha (0.8f)); g.setFont (font (8.5f));
        g.drawText (juce::String (juce::CharPointer_UTF8 ("click / drag: set steps \xc2\xb7 shift: snap \xc2\xb7 dbl-click: reset step \xc2\xb7 symbols below: step wave shape (click = next, right click = back) \xc2\xb7 drag the chip onto any knob")), I.helpRect, juce::Justification::centredLeft, true);
    }

    void SeqEditor::resized()
    {
        auto& I = *impl;
        I.full = getHeight() > 230;
        auto b = getLocalBounds().reduced (10, I.full ? 6 : 2);
        if (I.full) b.removeFromTop (16);
        const int ch = 18, cg = 3;
        auto row = b.removeFromTop (ch); b.removeFromTop (4);
        int cw = juce::jmin (60, (juce::jmin (row.getWidth(), 640) - 9 * cg) / 10);
        for (int i = 0; i < 10; ++i) I.chips[i]->setBounds (row.getX() + i * (cw + cg), row.getY(), cw, ch);
        { int x0 = row.getX() + 10 * (cw + cg) + 8; int kw0 = juce::jmin (130, row.getRight() - x0 - 72); I.keyStart->setVisible (kw0 >= 60); I.keyStart->setBounds (x0, row.getY(), juce::jmax (kw0, 1), ch);
          I.presetBtn.setBounds (juce::jmin (x0 + juce::jmax (kw0, 0) + 4, getWidth() - 76), row.getY(), 68, ch); }
        auto right = b.removeFromRight (290); b.removeFromRight (10);
        I.helpRect = b.removeFromBottom (12);
        I.cv.setBounds (b.withTrimmedBottom (2));
        auto c = right;
        auto r1 = c.removeFromTop (20); c.removeFromTop (3);
        auto r2 = c.removeFromTop (20); c.removeFromTop (4);
        if (I.full) c.removeFromTop (10);
        auto kn = I.full ? c.removeFromTop (juce::jmin (c.getHeight(), 80)) : c.removeFromBottom (juce::jmin (c.getHeight(), 60));
        int b1 = r1.getWidth() / 4, b2 = r2.getWidth() / 3, kw = kn.getWidth() / 4;
        for (int i = 0; i < 10; ++i)
        {
            for (int k = 0; k < 4; ++k) I.w[i * SeqEditor::Impl::NW + k]->setBounds (r1.getX() + k * b1 + 1, r1.getY(), b1 - 2, r1.getHeight());
            for (int k = 0; k < 3; ++k) I.w[i * SeqEditor::Impl::NW + 4 + k]->setBounds (r2.getX() + k * b2 + 1, r2.getY(), b2 - 2, r2.getHeight());
            for (int k = 0; k < 4; ++k) I.w[i * SeqEditor::Impl::NW + 7 + k]->setBounds (kn.getX() + k * kw, kn.getY(), kw, kn.getHeight());
        }
    }

    // ------------------------------------------------------------------ 303 pattern of the arpeggiator (Arp Mode 303)
    constexpr int A3_NOTE = 5200, A3_ACC = 5216, A3_SLD = 5232, A3_GATE = 5248, A3_LEN = 5264;
    // steps 1-16 sit at 5200.., steps 17-64 at 5500 + 48 * row + (step - 17); row 0 note, 1 accent, 2 slide, 3 gate
    inline int a3Id (int row, int k) { static const int lo[4] = { A3_NOTE, A3_ACC, A3_SLD, A3_GATE }; return k < 16 ? lo[row] + k : 5500 + 48 * row + (k - 16); }
    struct Arp303Editor : juce::Component, Ctx::Listener
    {
        Ctx& ctx; int lastStep = -1; int dragRow = -1; int setTo = 0; int pageNo = 0;   // pageNo: steps pageNo * 16 + 1 .. + 16
        explicit Arp303Editor (Ctx& c) : ctx (c) { ctx.addListener (this); }
        ~Arp303Editor() override { ctx.removeListener (this); }
        void paramChanged (int n, float) override { if ((n >= A3_NOTE && n <= A3_LEN) || (n >= 5500 && n < 5692)) repaint(); }
        static constexpr float rowH = 17.0f, labW = 44.0f;
        int lenOf() const { return juce::jlimit (1, 64, juce::roundToInt (ctx.get (A3_LEN))); }
        static constexpr float tabH = 14.0f;
        juce::Rectangle<float> tabRect (int t) const { auto r = getLocalBounds().toFloat().reduced (4.0f, 4.0f); r.removeFromLeft (labW); float w = juce::jmin (74.0f, r.getWidth() / 4.0f); return { r.getX() + t * (w + 3.0f), r.getBottom() - tabH, w, tabH }; }
        juce::Rectangle<float> notes() const { auto r = getLocalBounds().toFloat().reduced (4.0f, 4.0f); r.removeFromLeft (labW); return r.withTrimmedBottom (3 * rowH + 6.0f + tabH + 3.0f); }
        juce::Rectangle<float> rowRect (int row) const   // 0 gate, 1 accent, 2 slide
        {
            auto r = getLocalBounds().toFloat().reduced (4.0f, 4.0f); r.removeFromLeft (labW);
            return r.withTrimmedBottom (tabH + 3.0f).removeFromBottom (3 * rowH).withTrimmedTop (row * rowH).withHeight (rowH);
        }
        int colOf (float x) const { auto a = notes(); return pageNo * 16 + juce::jlimit (0, 15, (int) ((x - a.getX()) / (a.getWidth() / 16.0f))); }
        void paint (juce::Graphics& g) override
        {
            auto a = notes(); int len = lenOf(); float sw = a.getWidth() / 16.0f; const int off = pageNo * 16;
            g.setColour (juce::Colour (0xff0c0d0e)); g.fillRoundedRectangle (getLocalBounds().toFloat(), 4.0f);
            const float lo = -12.0f, hi = 24.0f;
            auto yOf = [&] (float semi) { return a.getBottom() - (semi - lo) / (hi - lo) * a.getHeight(); };
            g.setColour (dim.withAlpha (0.35f)); g.drawHorizontalLine ((int) yOf (0.0f), a.getX(), a.getRight()); g.drawHorizontalLine ((int) yOf (12.0f), a.getX(), a.getRight());
            g.setColour (dim.withAlpha (0.8f)); g.setFont (font (8.0f));
            g.drawText ("+12", 4, (int) yOf (12.0f) - 5, (int) labW - 4, 10, juce::Justification::centredRight); g.drawText ("root", 4, (int) yOf (0.0f) - 5, (int) labW - 4, 10, juce::Justification::centredRight);
            const char* names[3] = { "GATE", "ACCENT", "SLIDE" }; const int rowOf[3] = { 3, 1, 2 };
            for (int r = 0; r < 3; ++r) { auto rr = rowRect (r); g.drawText (names[r], 4, (int) rr.getY(), (int) labW - 4, (int) rr.getHeight(), juce::Justification::centredRight); }
            for (int t = 0; t < 4; ++t)   // page tabs: 1-16, 17-32, 33-48, 49-64 (dimmed when beyond the length)
            {
                auto tr = tabRect (t); bool sel = t == pageNo, used = t * 16 < len;
                g.setColour (sel ? red.withAlpha (0.85f) : juce::Colour (0xff1a1c1d)); g.fillRoundedRectangle (tr, 3.0f);
                g.setColour (sel ? juce::Colours::white : dim.withAlpha (used ? 0.95f : 0.4f)); g.setFont (font (8.0f, true));
                g.drawText (juce::String (t * 16 + 1) + "-" + juce::String (t * 16 + 16), tr.toNearestInt(), juce::Justification::centred);
            }
            for (int kk = 0; kk < 16; ++kk)
            {
                const int k = kk + off;
                bool act = k < len, gate = ctx.get (a3Id (3, k)) > 0.5f;
                auto cell = juce::Rectangle<float> (a.getX() + kk * sw + 1.5f, a.getY(), sw - 3.0f, a.getHeight());
                g.setColour (juce::Colour (act ? 0xff1a1c1d : 0xff121314)); g.fillRoundedRectangle (cell, 2.0f);
                float semi = ctx.get (a3Id (0, k)), y = yOf (semi), z = yOf (0.0f);
                juce::Rectangle<float> bar (cell.getX(), juce::jmin (y, z), cell.getWidth(), juce::jmax (std::abs (y - z), 3.0f));
                bool acc = ctx.get (a3Id (1, k)) > 0.5f;
                g.setColour ((acc ? juce::Colour (0xffff5a3c) : juce::Colour (0xffe8b84a)).withAlpha (act ? (gate ? 0.95f : 0.25f) : 0.2f)); g.fillRoundedRectangle (bar, 2.0f);
                g.setColour (dim.withAlpha (act ? 0.9f : 0.4f)); g.setFont (font (8.0f)); g.drawText (juce::String (k + 1), cell.toNearestInt().removeFromTop (10), juce::Justification::centred);
                g.drawText ((semi > 0 ? "+" : "") + juce::String (juce::roundToInt (semi)), cell.toNearestInt().removeFromBottom (11), juce::Justification::centred);
                for (int r = 0; r < 3; ++r)
                {
                    auto c = juce::Rectangle<float> (a.getX() + kk * sw + 1.5f, rowRect (r).getY() + 1.0f, sw - 3.0f, rowH - 2.0f);
                    bool on = ctx.get (a3Id (rowOf[r], k)) > 0.5f;
                    g.setColour (juce::Colour (act ? 0xff1a1c1d : 0xff121314)); g.fillRoundedRectangle (c, 2.0f);
                    if (on)
                    {
                        g.setColour ((r == 0 ? juce::Colour (0xffe8b84a) : r == 1 ? juce::Colour (0xffff5a3c) : juce::Colour (0xff4ad0e8)).withAlpha (act ? 0.95f : 0.3f));
                        if (r == 2) { g.fillRoundedRectangle (c.reduced (1.0f, 5.0f).withWidth (c.getWidth() + 2.0f), 2.0f); }   // slide: a bar that reaches into the next step
                        else g.fillRoundedRectangle (c.reduced (3.0f, 3.0f), 2.0f);
                    }
                }
            }
        }
        void mouseDown (const juce::MouseEvent& e) override
        {
            auto a = notes(); lastStep = -1; dragRow = -1;
            for (int t = 0; t < 4; ++t) if (tabRect (t).contains (e.position)) { pageNo = t; repaint(); return; }
            for (int r = 0; r < 3; ++r)
                if (rowRect (r).expanded (0.0f, 1.0f).contains (e.position))
                {
                    const int rowOf[3] = { 3, 1, 2 }; int k = colOf (e.position.x), id = a3Id (rowOf[r], k);
                    setTo = ctx.get (id) > 0.5f ? 0 : 1; dragRow = r; ctx.begin (id); ctx.set (id, (float) setTo); ctx.end (id); lastStep = k; repaint(); return;
                }
            if (a.contains (e.position) || e.position.y < a.getBottom()) { dragRow = 3; setNote (e); }
        }
        void setNote (const juce::MouseEvent& e)
        {
            auto a = notes(); int k = colOf (e.position.x);
            float semi = std::round (-12.0f + juce::jlimit (0.0f, 1.0f, 1.0f - (e.position.y - a.getY()) / a.getHeight()) * 36.0f);
            if (e.mods.isShiftDown()) semi = std::round (semi / 12.0f) * 12.0f;   // shift: octaves
            int id = a3Id (0, k); ctx.begin (id); ctx.set (id, juce::jlimit (-12.0f, 24.0f, semi)); ctx.end (id); lastStep = k; repaint();
        }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (dragRow == 3) setNote (e);
            else if (dragRow >= 0)   // paint the same state over the neighbouring steps
            {
                const int rowOf[3] = { 3, 1, 2 }; int k = colOf (e.position.x);
                if (k != lastStep) { int id = a3Id (rowOf[dragRow], k); ctx.begin (id); ctx.set (id, (float) setTo); ctx.end (id); lastStep = k; repaint(); }
            }
        }
        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            if (e.position.y < notes().getBottom()) { int id = a3Id (0, colOf (e.position.x)); ctx.begin (id); ctx.set (id, 0.0f); ctx.end (id); repaint(); }
        }
    };

    // ------------------------------------------------------------------ pattern bank of the 303 mode: files in <root>/303 Patterns (NjoA3Bank.h)
    struct A3Bank : juce::Component
    {
        Ctx& ctx; juce::Component& host; juce::String current; int hover = -1;
        A3Bank (Ctx& c, juce::Component& h) : ctx (c), host (h)
        {
            auto v = ctx.be.getStored ("a3Pattern"); if (v.isString()) current = v.toString();
        }
        enum { Name, Prev, Next, Save, SaveAs, Del, NB };
        juce::Rectangle<float> btn (int i) const
        {
            auto r = getLocalBounds().toFloat().reduced (0.0f, 1.0f);
            const float w[NB] = { 0, 22, 22, 46, 62, 40 };
            float x = r.getRight();
            for (int k = NB - 1; k >= 1; --k) { x -= w[k]; if (k == i) return { x, r.getY(), w[k], r.getHeight() }; x -= 3.0f; }
            return { r.getX(), r.getY(), x - r.getX(), r.getHeight() };
        }
        juce::File root() const { return ctx.be.rootFolder(); }
        juce::StringArray list() const { njo::a3::installFactory (root()); return njo::a3::names (root()); }
        njo::a3::Pattern read() const
        {
            njo::a3::Pattern p; p.len = juce::roundToInt (ctx.get (A3_LEN));
            for (int k = 0; k < njo::a3::STEPS; ++k)
            { p.note[k] = juce::roundToInt (ctx.get (a3Id (0, k))); p.acc[k] = ctx.get (a3Id (1, k)) > 0.5f; p.slide[k] = ctx.get (a3Id (2, k)) > 0.5f; p.gate[k] = ctx.get (a3Id (3, k)) > 0.5f; }
            return p;
        }
        void apply (const njo::a3::Pattern& p)
        {
            auto put = [&] (int id, float v) { if (std::abs (ctx.get (id) - v) > 0.001f) { ctx.begin (id); ctx.set (id, v); ctx.end (id); } };
            put (A3_LEN, (float) p.len);
            for (int k = 0; k < njo::a3::STEPS; ++k) { put (a3Id (0, k), (float) p.note[k]); put (a3Id (1, k), (float) p.acc[k]); put (a3Id (2, k), (float) p.slide[k]); put (a3Id (3, k), (float) p.gate[k]); }
        }
        void setCurrent (const juce::String& n) { current = n; ctx.be.setStored ("a3Pattern", n.isEmpty() ? juce::var() : juce::var (n)); repaint(); }
        void loadNamed (const juce::String& n)
        {
            njo::a3::Pattern p;
            if (njo::a3::load (root(), n, p)) { apply (p); setCurrent (n); ctx.status ("303 PATTERN: " + n.toUpperCase()); }
            else ctx.status ("303 PATTERN NOT FOUND");
        }
        void step (int d)
        {
            auto l = list(); if (l.isEmpty()) return;
            int i = l.indexOf (current); i = i < 0 ? (d > 0 ? 0 : l.size() - 1) : (i + d + l.size()) % l.size();
            loadNamed (l[i]);
        }
        void doSave (const juce::String& n)
        {
            if (njo::a3::save (root(), n, read())) { setCurrent (njo::a3::safeName (n)); ctx.status ("303 PATTERN SAVED: " + njo::a3::safeName (n).toUpperCase()); }
            else ctx.status ("303 PATTERN NOT SAVED");
        }
        void ask (const juce::String& title, const juce::String& msg, const juce::String& initial, const juce::String& okText, bool text, std::function<void (const juce::String&)> done)
        {
            auto* w = new juce::AlertWindow (title, msg, text ? juce::MessageBoxIconType::NoIcon : juce::MessageBoxIconType::WarningIcon);
            if (text) { w->addTextEditor ("n", initial, {}); if (auto* te = w->getTextEditor ("n")) { te->setInputRestrictions (60); te->selectAll(); } }
            w->addButton (okText, 1, juce::KeyPress (juce::KeyPress::returnKey));
            w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            host.addAndMakeVisible (w); w->setCentrePosition (host.getLocalBounds().getCentre());
            juce::Component::SafePointer<juce::Component> sp (this);
            w->enterModalState (true, juce::ModalCallbackFunction::create ([sp, w, done, text] (int r)
            { if (sp != nullptr && r == 1 && done) done (text ? w->getTextEditorContents ("n") : juce::String()); }), true);
        }
        void saveAs() { ask ("Save 303 pattern", "Name of the pattern:", current.isEmpty() ? juce::String ("My pattern") : current, "Save", true, [this] (const juce::String& n) { if (njo::a3::safeName (n).isNotEmpty()) doSave (n); }); }
        void paint (juce::Graphics& g) override
        {
            const char* lab[NB] = { "", "<", ">", "SAVE", "SAVE AS", "DEL" };
            for (int i = 0; i < NB; ++i)
            {
                auto r = btn (i); bool hv = hover == i;
                g.setColour (juce::Colour (hv ? 0xff2a2d30 : 0xff1a1c1d)); g.fillRoundedRectangle (r, 3.0f);
                g.setColour (hv ? red : juce::Colour (0xff3a3d41)); g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.0f);
                g.setColour (i == Name || hv ? juce::Colours::white : dim); g.setFont (font (i == Name ? 9.0f : 8.0f, true));
                if (i == Name)
                {
                    g.drawText (current.isEmpty() ? juce::String ("303 PATTERN  -  (none)") : "303 PATTERN  -  " + current, r.reduced (8, 0).withTrimmedRight (14), juce::Justification::centredLeft);
                    juce::Path tri; auto ar = juce::Rectangle<float> (8, 5).withCentre ({ r.getRight() - 10, r.getCentreY() });
                    tri.addTriangle (ar.getX(), ar.getY(), ar.getRight(), ar.getY(), ar.getCentreX(), ar.getBottom()); g.setColour (red); g.fillPath (tri);
                }
                else g.drawText (lab[i], r.toNearestInt(), juce::Justification::centred);
            }
        }
        int hit (juce::Point<float> p) const { for (int i = 0; i < NB; ++i) if (btn (i).contains (p)) return i; return -1; }
        void mouseMove (const juce::MouseEvent& e) override { int h = hit (e.position); if (h != hover) { hover = h; repaint(); } }
        void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
        void mouseDown (const juce::MouseEvent& e) override
        {
            switch (hit (e.position))
            {
                case Name:
                {
                    auto l = list(); juce::PopupMenu m;
                    if (l.isEmpty()) m.addItem (1, "(no patterns saved)", false);
                    for (int i = 0; i < l.size(); ++i) m.addItem (i + 1, l[i], true, l[i] == current);
                    juce::Component::SafePointer<A3Bank> sp (this);
                    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [sp, l] (int r) { if (sp != nullptr && r > 0 && r <= l.size()) sp->loadNamed (l[r - 1]); });
                    break;
                }
                case Prev: step (-1); break;
                case Next: step (1); break;
                case Save: if (current.isEmpty()) saveAs(); else doSave (current); break;
                case SaveAs: saveAs(); break;
                case Del:
                    if (current.isNotEmpty())
                    {
                        auto n = current;
                        ask ("Delete 303 pattern", "Delete the pattern \"" + n + "\" from the pattern folder?", {}, "Delete", false, [this, n] (const juce::String&)
                            { if (njo::a3::remove (root(), n)) { setCurrent ({}); ctx.status ("303 PATTERN DELETED"); } });
                    }
                    break;
                default: break;
            }
        }
    };

    // ------------------------------------------------------------------ Euclid / Poly mode: four lanes with their own length (polyrhythm)
    struct EuclidEditor : juce::Component, Ctx::Listener
    {
        Ctx& ctx; juce::OwnedArray<ParamWidget> w;   // 4 lanes x 7 (On, Steps, Pulses, Rotation, Offset, Probability, Ratchet)
        juce::Rectangle<float> pat[4];
        explicit EuclidEditor (Ctx& c) : ctx (c)
        {
            ctx.addListener (this);
            for (int l = 0; l < 4; ++l)
                for (int k = 0; k < 7; ++k)
                {
                    auto* x = w.add (makeWidget (c, 5710 + 8 * l + k, k != 0).release());
                    if (k != 0) x->setLook (true);
                    addAndMakeVisible (x);
                }
        }
        ~EuclidEditor() override { ctx.removeListener (this); }
        void paramChanged (int n, float) override { if (n >= 5710 && n < 5742) repaint(); }
        juce::Rectangle<int> laneRect (int l) const { auto r = getLocalBounds(); int h = r.getHeight() / 4; return r.withY (l * h).withHeight (h); }
        void resized() override
        {
            for (int l = 0; l < 4; ++l)
            {
                auto r = laneRect (l).reduced (2, 1);
                auto on = r.removeFromLeft (50); w[(size_t) (l * 7)]->setBounds (on.withSizeKeepingCentre (46, juce::jmin (40, on.getHeight())));
                int kw = juce::jmin (64, r.getWidth() / 4);
                auto kn = r.removeFromRight (kw * 6);
                for (int k = 1; k < 7; ++k) w[(size_t) (l * 7 + k)]->setBounds (kn.removeFromLeft (kw));
                pat[l] = r.reduced (8, 6).toFloat();
            }
        }
        // the same rule as the DSP: step i of a lane hits when ((i + rotation) % steps * pulses) % steps < pulses
        static bool hit (int i, int len, int pul, int rot) { return pul > 0 && (((i % len) + rot) % len * pul) % len < pul; }
        void paint (juce::Graphics& g) override
        {
            const juce::Colour cols[4] = { juce::Colour (0xffe8b84a), juce::Colour (0xff4ad0e8), juce::Colour (0xffff5a3c), juce::Colour (0xff7ad87a) };
            for (int l = 0; l < 4; ++l)
            {
                auto lr = laneRect (l).toFloat().reduced (2.0f, 1.0f);
                bool on = ctx.get (5710 + 8 * l) > 0.5f;
                g.setColour (juce::Colour (0xff0c0d0e)); g.fillRoundedRectangle (lr, 4.0f);
                int len = juce::jlimit (1, 64, juce::roundToInt (ctx.get (5711 + 8 * l))), pul = juce::jlimit (0, len, juce::roundToInt (ctx.get (5712 + 8 * l))), rot = juce::roundToInt (ctx.get (5713 + 8 * l));
                auto p = pat[l]; float cw = p.getWidth() / (float) len;
                g.setColour (dim.withAlpha (on ? 0.9f : 0.4f)); g.setFont (font (8.5f, true));
                g.drawText ("LANE " + juce::String (l + 1) + "   " + juce::String (pul) + " / " + juce::String (len), p.withHeight (12).toNearestInt(), juce::Justification::centredLeft);
                auto strip = p.withTrimmedTop (16);
                for (int i = 0; i < len; ++i)
                {
                    auto c = juce::Rectangle<float> (strip.getX() + i * cw + 1.0f, strip.getY(), juce::jmax (cw - 2.0f, 1.0f), strip.getHeight());
                    bool h = hit (i, len, pul, rot);
                    g.setColour (h ? cols[l].withAlpha (on ? 0.95f : 0.3f) : juce::Colour (0xff1a1c1d).withAlpha (on ? 1.0f : 0.6f)); g.fillRoundedRectangle (c, 2.0f);
                    if (i == 0) { g.setColour (dim.withAlpha (0.6f)); g.drawRoundedRectangle (c.reduced (0.5f), 2.0f, 1.0f); }
                }
            }
        }
    };

    // ------------------------------------------------------------------ Melodic mode: up to 64 steps with note, velocity, length, chord, probability, ratchet and gate
    struct MelodicEditor : juce::Component, Ctx::Listener
    {
        static constexpr int ML_LEN = 5800, ML_BASE = 5810;
        struct LaneInfo { const char* name; int lo, hi, dflt; };
        static constexpr LaneInfo lanes[6] = { { "NOTE", -24, 24, 0 }, { "VELOCITY", 1, 127, 100 }, { "LENGTH", 10, 400, 80 }, { "CHORD", 0, 8, 0 }, { "PROB", 0, 100, 100 }, { "RATCHET", 1, 4, 1 } };
        Ctx& ctx; int pageNo = 0, lane = 0, lastStep = -1, dragRow = -1, setTo = 0;
        juce::TextButton presetBtn { "PRESETS" }, morseBtn { "MORSE" };
        juce::String morseInfo;   // the Morse text of the last conversion, shown next to the buttons
        explicit MelodicEditor (Ctx& c) : ctx (c)
        {
            ctx.addListener (this); presetBtn.onClick = [this] { showPresets(); }; addAndMakeVisible (presetBtn);
            morseBtn.onClick = [this] { showMorse(); }; addAndMakeVisible (morseBtn);
        }
        ~MelodicEditor() override { ctx.removeListener (this); }
        void resized() override
        {
            auto r = chipRect (5); const int x = juce::roundToInt (r.getRight()) + 12, y = juce::roundToInt (r.getY());
            presetBtn.setBounds (x, y, 72, 14); morseBtn.setBounds (x + 78, y, 60, 14);
        }
        // text -> Morse code -> steps (NjoMorse.h): the pattern replaces the steps of the Melodic mode
        void showMorse()
        {
            static juce::String lastText = "SOS"; static int lastTiming = 1, lastPitch = 1;
            auto* w = new juce::AlertWindow ("Text to Morse code", "Every dit and dah becomes a step; the pattern replaces the 64 steps of this mode (up to 64 steps, the rest of the text is cut).", juce::MessageBoxIconType::NoIcon, this);
            w->addTextEditor ("text", lastText, "Text");
            w->addComboBox ("timing", { "Compact: one step per signal", "Exact: one step per time unit (real Morse rhythm)" }, "Timing");
            w->addComboBox ("pitch", { "Dah on the same note", "Dah a fifth above the dit", "Dah an octave above the dit", "Dah a fourth below the dit" }, "Pitch");
            w->getComboBoxComponent ("timing")->setSelectedItemIndex (lastTiming); w->getComboBoxComponent ("pitch")->setSelectedItemIndex (lastPitch);
            w->addButton ("Make steps", 1, juce::KeyPress (juce::KeyPress::returnKey)); w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            w->enterModalState (true, juce::ModalCallbackFunction::create ([this, w] (int res)
            {
                if (res != 1) return;
                lastText = w->getTextEditorContents ("text"); lastTiming = w->getComboBoxComponent ("timing")->getSelectedItemIndex(); lastPitch = w->getComboBoxComponent ("pitch")->getSelectedItemIndex();
                njo::morse::Options o; o.compact = lastTiming == 0; o.dahPitch = lastPitch;
                auto m = njo::morse::toSteps (lastText.toStdString(), o);
                njo::melpre::Preset p; p.group = "Morse"; p.name = lastText.substring (0, 24);
                for (int k = 0; k < 64; ++k)
                {
                    auto u = (size_t) k; const bool have = k < m.used;
                    p.note[u] = have ? m.steps[u].note : 0; p.vel[u] = have ? m.steps[u].vel : 100; p.length[u] = have ? m.steps[u].length : 80;
                    p.chord[u] = 0; p.prob[u] = 100; p.ratchet[u] = 1; p.gate[u] = have && m.steps[u].gate ? 1 : 0;
                }
                p.len = m.used;
                morseInfo = juce::String (m.morse) + (m.truncated ? "   (CUT AT 64 STEPS)" : "");
                apply (p);
            }), true);
        }
        void apply (const njo::melpre::Preset& p)
        {
            auto put = [this] (int id, int v) { ctx.begin (id); ctx.set (id, (float) v); ctx.end (id); };
            put (ML_LEN, p.len);
            for (int k = 0; k < 64; ++k)
            {
                auto u = (size_t) k;
                const int vals[7] = { p.note[u], p.vel[u], p.length[u], p.chord[u], p.prob[u], p.ratchet[u], p.gate[u] };
                for (int r = 0; r < 7; ++r) put (idOf (r, k), vals[r]);
            }
            repaint();
        }
        void showPresets()
        {
            static const auto L = njo::melpre::all();
            njo::pbrowse::ParamSourceSpec sp; sp.key = "mel"; sp.title = "Melodic presets"; sp.subdir = "MelodicPresets"; sp.ext = "nmel"; sp.defaultName = "My melody"; sp.root = ctx.be.rootFolder();
            for (size_t i = 0; i < L.size(); ++i) sp.factory.push_back ({ "f:" + juce::String ((int) i), L[i].name, L[i].group, false });
            sp.applyFactory = [this] (int n) { apply (L[(size_t) n]); };
            sp.ids = [] { std::vector<int> v { ML_LEN }; for (int r = 0; r < 7; ++r) for (int k = 0; k < 64; ++k) v.push_back (idOf (r, k)); return v; };
            sp.get = [this] (int id) { return ctx.get (id); };
            sp.set = [this] (int id, float v) { ctx.begin (id); ctx.set (id, v); ctx.end (id); };
            njo::pbrowse::open (*this, njo::pbrowse::makeParamSource (sp));
        }
        void paramChanged (int n, float) override { if (n == ML_LEN || (n >= ML_BASE && n < ML_BASE + 448)) repaint(); }
        static int idOf (int row, int k) { return ML_BASE + 64 * row + k; }
        static constexpr float labW = 44.0f, rowH = 17.0f, tabH = 14.0f;
        int lenOf() const { return juce::jlimit (1, 64, juce::roundToInt (ctx.get (ML_LEN))); }
        juce::Rectangle<float> inner() const { auto r = getLocalBounds().toFloat().reduced (4.0f, 4.0f); r.removeFromLeft (labW); return r; }
        juce::Rectangle<float> chipRect (int i) const { auto r = inner(); return { r.getX() + i * 78.0f, r.getY(), 74.0f, 14.0f }; }
        juce::Rectangle<float> bars() const { auto r = inner(); r.removeFromTop (18); return r.withTrimmedBottom (rowH + tabH + 8.0f); }
        juce::Rectangle<float> gateRect() const { auto r = inner(); r.removeFromBottom (tabH + 3.0f); return r.removeFromBottom (rowH); }
        juce::Rectangle<float> tabRect (int t) const { auto r = inner(); float w = juce::jmin (74.0f, r.getWidth() / 4.0f); return { r.getX() + t * (w + 3.0f), r.getBottom() - tabH, w, tabH }; }
        int colOf (float x) const { auto a = bars(); return pageNo * 16 + juce::jlimit (0, 15, (int) ((x - a.getX()) / (a.getWidth() / 16.0f))); }
        static juce::String chordName (int c) { static const char* n[9] = { "-", "Oct", "5th", "Maj", "Min", "Sus4", "Maj7", "Min7", "Dim" }; return n[juce::jlimit (0, 8, c)]; }
        juce::String valText (int v) const
        {
            if (lane == 3) return chordName (v);
            if (lane == 5) return "x" + juce::String (v);
            return (lane == 0 && v > 0 ? "+" : "") + juce::String (v);
        }
        void paint (juce::Graphics& g) override
        {
            auto a = bars(); int len = lenOf(); float sw = a.getWidth() / 16.0f; const int off = pageNo * 16; const auto& li = lanes[lane];
            g.setColour (juce::Colour (0xff0c0d0e)); g.fillRoundedRectangle (getLocalBounds().toFloat(), 4.0f);
            if (morseInfo.isNotEmpty())
            {
                g.setColour (dim.withAlpha (0.9f)); g.setFont (font (8.0f));
                g.drawText (morseInfo, morseBtn.getRight() + 8, morseBtn.getY(), getWidth() - morseBtn.getRight() - 12, morseBtn.getHeight(), juce::Justification::centredLeft, true);
            }
            for (int i = 0; i < 6; ++i)
            {
                auto cr = chipRect (i); bool sel = i == lane;
                g.setColour (sel ? red.withAlpha (0.85f) : juce::Colour (0xff1a1c1d)); g.fillRoundedRectangle (cr, 3.0f);
                g.setColour (sel ? juce::Colours::white : dim); g.setFont (font (8.0f, true)); g.drawText (lanes[i].name, cr.toNearestInt(), juce::Justification::centred);
            }
            auto yOf = [&] (float v) { return a.getBottom() - (v - (float) li.lo) / (float) (li.hi - li.lo) * a.getHeight(); };
            if (lane == 0) { g.setColour (dim.withAlpha (0.35f)); g.drawHorizontalLine ((int) yOf (0.0f), a.getX(), a.getRight()); g.drawHorizontalLine ((int) yOf (12.0f), a.getX(), a.getRight()); }
            g.setColour (dim.withAlpha (0.8f)); g.setFont (font (8.0f));
            g.drawText (lane == 0 ? "root" : juce::String (li.hi), 4, (int) (lane == 0 ? yOf (0.0f) : a.getY()) - 5, (int) labW - 4, 10, juce::Justification::centredRight);
            g.drawText ("GATE", 4, (int) gateRect().getY(), (int) labW - 4, (int) gateRect().getHeight(), juce::Justification::centredRight);
            for (int t = 0; t < 4; ++t)
            {
                auto tr = tabRect (t); bool sel = t == pageNo, used = t * 16 < len;
                g.setColour (sel ? red.withAlpha (0.85f) : juce::Colour (0xff1a1c1d)); g.fillRoundedRectangle (tr, 3.0f);
                g.setColour (sel ? juce::Colours::white : dim.withAlpha (used ? 0.95f : 0.4f)); g.setFont (font (8.0f, true));
                g.drawText (juce::String (t * 16 + 1) + "-" + juce::String (t * 16 + 16), tr.toNearestInt(), juce::Justification::centred);
            }
            for (int kk = 0; kk < 16; ++kk)
            {
                const int k = kk + off; bool act = k < len, gate = ctx.get (idOf (6, k)) > 0.5f;
                auto cell = juce::Rectangle<float> (a.getX() + kk * sw + 1.5f, a.getY(), sw - 3.0f, a.getHeight());
                g.setColour (juce::Colour (act ? 0xff1a1c1d : 0xff121314)); g.fillRoundedRectangle (cell, 2.0f);
                float v = ctx.get (idOf (lane, k)), y = yOf (v), z = lane == 0 ? yOf (0.0f) : a.getBottom();
                juce::Rectangle<float> bar (cell.getX(), juce::jmin (y, z), cell.getWidth(), juce::jmax (std::abs (y - z), 3.0f));
                g.setColour (juce::Colour (0xffe8b84a).withAlpha (act ? (gate ? 0.95f : 0.25f) : 0.2f)); g.fillRoundedRectangle (bar, 2.0f);
                g.setColour (dim.withAlpha (act ? 0.9f : 0.4f)); g.setFont (font (8.0f));
                g.drawText (juce::String (k + 1), cell.toNearestInt().removeFromTop (10), juce::Justification::centred);
                g.drawText (valText (juce::roundToInt (v)), cell.toNearestInt().removeFromBottom (11), juce::Justification::centred);
                auto c = juce::Rectangle<float> (a.getX() + kk * sw + 1.5f, gateRect().getY() + 1.0f, sw - 3.0f, rowH - 2.0f);
                g.setColour (juce::Colour (act ? 0xff1a1c1d : 0xff121314)); g.fillRoundedRectangle (c, 2.0f);
                if (gate) { g.setColour (juce::Colour (0xffe8b84a).withAlpha (act ? 0.95f : 0.3f)); g.fillRoundedRectangle (c.reduced (3.0f, 3.0f), 2.0f); }
            }
        }
        void setStep (const juce::MouseEvent& e)
        {
            auto a = bars(); const auto& li = lanes[lane]; int k = colOf (e.position.x);
            float v = (float) li.lo + juce::jlimit (0.0f, 1.0f, 1.0f - (e.position.y - a.getY()) / a.getHeight()) * (float) (li.hi - li.lo);
            if (lane == 0 && e.mods.isShiftDown()) v = std::round (v / 12.0f) * 12.0f;
            if (lane == 2) v = std::round (v / 5.0f) * 5.0f;
            int id = idOf (lane, k); ctx.begin (id); ctx.set (id, juce::jlimit ((float) li.lo, (float) li.hi, std::round (v))); ctx.end (id); lastStep = k; repaint();
        }
        void mouseDown (const juce::MouseEvent& e) override
        {
            lastStep = -1; dragRow = -1;
            for (int i = 0; i < 6; ++i) if (chipRect (i).contains (e.position)) { lane = i; repaint(); return; }
            for (int t = 0; t < 4; ++t) if (tabRect (t).contains (e.position)) { pageNo = t; repaint(); return; }
            if (gateRect().expanded (0.0f, 1.0f).contains (e.position))
            {
                int k = colOf (e.position.x), id = idOf (6, k); setTo = ctx.get (id) > 0.5f ? 0 : 1; dragRow = 6;
                ctx.begin (id); ctx.set (id, (float) setTo); ctx.end (id); lastStep = k; repaint(); return;
            }
            if (bars().contains (e.position)) { dragRow = 7; setStep (e); }
        }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (dragRow == 7) setStep (e);
            else if (dragRow == 6) { int k = colOf (e.position.x); if (k != lastStep) { int id = idOf (6, k); ctx.begin (id); ctx.set (id, (float) setTo); ctx.end (id); lastStep = k; repaint(); } }
        }
        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            if (bars().contains (e.position)) { int id = idOf (lane, colOf (e.position.x)); ctx.begin (id); ctx.set (id, (float) lanes[lane].dflt); ctx.end (id); repaint(); }
        }
    };

    // ------------------------------------------------------------------ Generative mode: turing machine / random walk in a scale
    struct GenEditor : juce::Component, Ctx::Listener
    {
        Ctx& ctx; juce::OwnedArray<ParamWidget> w;   // 5750 .. 5759: Type, Scale, Range, Shift, Loop, Mutation, Max Step, Bias, Rest, Ratchet
        explicit GenEditor (Ctx& c) : ctx (c)
        {
            ctx.addListener (this);
            for (int k = 0; k < 10; ++k)
            {
                auto* x = w.add (makeWidget (c, 5750 + k, k >= 2).release());
                if (k >= 2) x->setLook (true);
                addAndMakeVisible (x);
            }
            refresh();
        }
        ~GenEditor() override { ctx.removeListener (this); }
        void refresh()
        {
            bool turing = juce::roundToInt (ctx.get (5750)) == 0;
            for (int k : { 4, 5 }) w[(size_t) k]->setAlpha (turing ? 1.0f : 0.35f);   // loop, mutation
            for (int k : { 6, 7 }) w[(size_t) k]->setAlpha (turing ? 0.35f : 1.0f);   // max step, bias
        }
        void paramChanged (int n, float) override { if (n == 5750) refresh(); }
        void resized() override
        {
            auto r = getLocalBounds().reduced (6, 4);
            auto top = r.removeFromTop (46);
            w[0]->setBounds (top.removeFromLeft (r.getWidth() / 4).reduced (4, 0)); w[1]->setBounds (top.removeFromLeft (r.getWidth() / 4).reduced (4, 0));
            int kw = r.getWidth() / 8;
            auto kr = r.removeFromTop (juce::jmin (r.getHeight() - 20, 110));
            for (int k = 2; k < 10; ++k) w[(size_t) k]->setBounds (kr.removeFromLeft (kw));
        }
        void paint (juce::Graphics& g) override
        {
            g.setColour (juce::Colour (0xff0c0d0e)); g.fillRoundedRectangle (getLocalBounds().toFloat(), 4.0f);
            g.setColour (dim.withAlpha (0.8f)); g.setFont (font (8.5f));
            g.drawText (juce::roundToInt (ctx.get (5750)) == 0 ? "Turing machine: a shift register of Loop bits; Mutation flips the bit that wraps around (0 % = a fixed loop, 100 % = random)."
                                                               : "Random walk: every step moves up to Max Step scale degrees, Bias pushes it up (+) or down (-).",
                        getLocalBounds().withTrimmedTop (getHeight() - 16).reduced (10, 0), juce::Justification::centredLeft);
        }
    };

    // ------------------------------------------------------------------ MIDI FX rack bar: the six slots and the oscillators of the shown slot
    struct MfxBar : juce::Component
    {
        Ctx& c; juce::Rectangle<int> slotR[6], oscR[6], hint;
        explicit MfxBar (Ctx& cc) : c (cc) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
        MfxRack* rack() const { return c.mfx.get(); }
        void resized() override
        {
            auto r = getLocalBounds(); r.removeFromLeft (62);
            for (int k = 0; k < 6; ++k) { slotR[k] = r.removeFromLeft (92).reduced (1, 0); }
            r.removeFromLeft (14); r.removeFromLeft (64);
            for (int o = 0; o < 6; ++o) oscR[o] = r.removeFromLeft (26).reduced (1, 0);
            r.removeFromLeft (10); hint = r;
        }
        void paint (juce::Graphics& g) override
        {
            auto* rk = rack(); if (rk == nullptr) return;
            static const char* modes[15] = { "ARP UP", "ARP DOWN", "ARP U/D", "ARP RND", "ARP PLAYED", "303", "EUCLID", "MELODIC", "GENERATIVE", "GALTON", "BOUNCE", "CELLULAR", "PLINKO", "HANENBOW", "LUMINARIA" };
            g.setColour (red); g.setFont (impact (10.0f)); g.drawText ("MIDI FX", 0, 0, 58, getHeight(), juce::Justification::centredLeft);
            int used = 0;
            for (int k = 0; k < 6; ++k)
            {
                const bool on = rk->slotOn (k), cur = k == rk->selected();
                paintButton (g, slotR[k].toFloat().reduced (0.5f), cur, false, false, 3.0f);
                g.setColour (on ? juce::Colour (0xff62e07a) : juce::Colour (0xff3a3d41)); g.fillEllipse ((float) slotR[k].getX() + 6.0f, (float) slotR[k].getCentreY() - 3.0f, 6.0f, 6.0f);
                g.setColour (cur ? juce::Colour (0xff101112) : (on ? ink : dim)); g.setFont (font (8.5f, true));
                g.drawText (juce::String (k + 1) + " " + (on ? modes[juce::jlimit (0, 14, rk->slotMode (k))] : "OFF"), slotR[k].withTrimmedLeft (16), juce::Justification::centredLeft, true);
                if (on) used |= rk->mask (k);
            }
            g.setColour (dim); g.setFont (font (8.5f, true));
            g.drawText ("PLAYS ON", slotR[5].getRight() + 14, 0, 64, getHeight(), juce::Justification::centredLeft);
            const int m = rk->mask (rk->selected());
            for (int o = 0; o < 6; ++o)
            {
                const bool on = ((m >> o) & 1) != 0;
                paintButton (g, oscR[o].toFloat().reduced (0.5f), on, false, false, 3.0f);
                g.setColour (on ? juce::Colour (0xff101112) : ink); g.setFont (font (9.0f, true)); g.drawText (juce::String (o + 1), oscR[o], juce::Justification::centred);
            }
            juce::String keys; for (int o = 0; o < 6; ++o) if (((used >> o) & 1) == 0) keys += juce::String (o + 1) + " ";
            g.setColour (dim.withAlpha (0.85f)); g.setFont (font (8.5f));
            g.drawText ("keys play OSC " + (keys.isEmpty() ? juce::String ("-") : keys.trim()) + " directly", hint, juce::Justification::centredLeft, true);
        }
        void mouseUp (const juce::MouseEvent& e) override
        {
            auto* rk = rack(); if (rk == nullptr || ! getLocalBounds().contains (e.getPosition())) return;
            for (int k = 0; k < 6; ++k) if (slotR[k].contains (e.getPosition())) { rk->select (k); repaint(); return; }
            for (int o = 0; o < 6; ++o) if (oscR[o].contains (e.getPosition())) { const int s = rk->selected(); rk->setMask (s, rk->mask (s) ^ (1 << o)); repaint(); return; }
        }
    };

    // ------------------------------------------------------------------ page: sequencers + arpeggiator
    struct SeqArpPage::Impl
    {
        SeqEditor seq;
        Arp303Editor a3;
        std::unique_ptr<A3Bank> bank;
        std::unique_ptr<ParamWidget> a3Len, mlLen;
        EuclidEditor eu; MelodicEditor ml; GenEditor gn;
        midifx::Plinko plk; midifx::Bounce bnc; midifx::Cellular cel; midifx::Board brd; midifx::Hanenbow hnb; midifx::Luminaria lum;
        InspPanel insp;
        std::unique_ptr<MfxBar> rack;
        struct Tab : juce::Component { juce::String text; bool on = false; std::function<void()> click; void paint (juce::Graphics& g) override { paintButton (g, getLocalBounds().toFloat().reduced (0.5f), on, false, false, 3.0f); g.setColour (on ? juce::Colour (0xff101112) : ink); g.setFont (font (9.0f, true)); g.drawText (text, getLocalBounds(), juce::Justification::centred); } void mouseUp (const juce::MouseEvent& e) override { if (getLocalBounds().contains (e.getPosition()) && click) click(); } } tabSeq, tabInsp;
        bool inspView = false; Tab tabFx[6];
        std::function<void (bool)> showView;
        Ctx* ctxp = nullptr;
        juce::OwnedArray<ParamWidget> w;     // On, Mode, Octaves, Sync, Division, Rate, Gate, Latch
        juce::Rectangle<int> arpRect;
        int mode = 0;   // arp mode: 5 = 303, 6 = Euclid / Poly, 7 = Melodic, 8 = Generative, 9 = Plinko, 10 = Bounce, 11 = Cellular
        void vis (bool sv)   // which editor shows: modes 9..11 have the whole page, without the step sequencer
        {
            plk.setVisible (sv && mode == 9); bnc.setVisible (sv && mode == 10); cel.setVisible (sv && mode == 11); brd.setVisible (sv && mode == 12); hnb.setVisible (sv && mode == 13); lum.setVisible (sv && mode == 14);
            seq.setVisible (sv && mode < 9);
        }
        explicit Impl (Ctx& c) : seq (c), a3 (c), eu (c), ml (c), gn (c), plk (c), bnc (c), cel (c), brd (c), hnb (c), lum (c), insp (c) {}
    };

    SeqArpPage::SeqArpPage (Ctx& c) : impl (new Impl (c))
    {
        auto& I = *impl;
        addAndMakeVisible (I.seq);
        addChildComponent (I.a3);
        I.a3Len = makeWidget (c, A3_LEN, true); I.a3Len->setLook (true); addChildComponent (*I.a3Len);
        I.bank.reset (new A3Bank (c, *this)); addChildComponent (*I.bank);
        addChildComponent (I.eu); addChildComponent (I.ml); addChildComponent (I.gn); addChildComponent (I.plk); addChildComponent (I.bnc); addChildComponent (I.cel); addChildComponent (I.brd); addChildComponent (I.hnb); addChildComponent (I.lum);
        addChildComponent (I.insp);
        I.rack.reset (new MfxBar (c)); addAndMakeVisible (*I.rack);
        I.tabSeq.text = "SEQUENCER / ARP"; I.tabInsp.text = "INSPIRATOR"; I.tabSeq.on = true;
        I.tabFx[0].text = "PLINKO"; I.tabFx[1].text = "GALTON"; I.tabFx[2].text = "BOUNCE"; I.tabFx[3].text = "CELLULAR"; I.tabFx[4].text = "HANENBOW"; I.tabFx[5].text = "LUMINARIA";
        auto showView = [this] (bool insp)
        {
            auto& J = *impl; J.inspView = insp; J.tabSeq.on = ! insp; J.tabInsp.on = insp;
            J.seq.setVisible (! insp && J.mode < 9); J.insp.setVisible (insp); J.vis (! insp);
            for (auto* x : J.w) x->setVisible (! insp);
            const int m = J.mode;
            J.a3.setVisible (! insp && m == 5); J.a3Len->setVisible (! insp && m == 5); J.bank->setVisible (! insp && m == 5);
            J.eu.setVisible (! insp && m == 6); J.ml.setVisible (! insp && m == 7); J.mlLen->setVisible (! insp && m == 7); J.gn.setVisible (! insp && m == 8);
            J.tabSeq.on = ! insp && J.mode < 9; for (int q = 0; q < 6; ++q) { J.tabFx[q].on = ! insp && J.mode == kFxModes[q]; J.tabFx[q].repaint(); }
            J.tabSeq.repaint(); J.tabInsp.repaint(); resized(); repaint();
        };
        I.showView = showView;
        I.tabSeq.click = [this, &c, showView] { if (impl->mode >= 9) { c.begin (ARP_BASE + 1); c.set (ARP_BASE + 1, 0.0f); c.end (ARP_BASE + 1); } showView (false); }; I.tabInsp.click = [showView] { showView (true); };
        addAndMakeVisible (I.tabSeq); addAndMakeVisible (I.tabInsp);
        for (int q = 0; q < 6; ++q)
        {
            addAndMakeVisible (I.tabFx[q]);
            I.tabFx[q].click = [this, &c, q, showView]   // PLINKO / BOUNCE / CELLULAR: switch the arpeggiator on in that mode
            {
                for (auto pr : { std::pair<int, float> { ARP_BASE, 1.0f }, { ARP_BASE + 1, (float) kFxModes[q] } }) { c.begin (pr.first); c.set (pr.first, pr.second); c.end (pr.first); }
                showView (false);
            };
        }
        I.mlLen = makeWidget (c, MelodicEditor::ML_LEN, true); I.mlLen->setLook (true); addChildComponent (*I.mlLen);
        c.addListener (this); I.ctxp = &c;
        const bool knob[8] = { false, false, false, false, false, true, true, false };
        for (int k = 0; k < 8; ++k)
        {
            auto* x = I.w.add (makeWidget (c, ARP_BASE + k, knob[k]).release());
            if (knob[k]) x->setLook (true);
            addAndMakeVisible (x);
        }
        paramChanged (ARP_BASE + 1, c.get (ARP_BASE + 1));
    }
    void SeqArpPage::inspShowPresets() { impl->insp.showPresets(); }
    void SeqArpPage::inspRandomChords() { impl->insp.randomizeChords(); }
    void SeqArpPage::inspExtras (bool b) { impl->insp.extras = b; impl->insp.extraB.accent = b; impl->insp.refresh(); }
    void SeqArpPage::showInspirator (bool b) { if (impl->showView) impl->showView (b); }
    SeqArpPage::~SeqArpPage() { if (impl->ctxp) impl->ctxp->removeListener (this); }
    void SeqArpPage::paramChanged (int num, float v)
    {
        if (impl->rack && (num == ARP_BASE || num == ARP_BASE + 1 || (num >= MfxRack::SEL && num <= MfxRack::MASK + 5))) impl->rack->repaint();
        if (num != ARP_BASE + 1) return;
        int m = juce::roundToInt (v);
        if (m < 5 || m > 14) m = 0;
        if (m != impl->mode)
        {
            auto& I = *impl; I.mode = m;
            const bool sv = ! I.inspView;
            I.a3.setVisible (sv && m == 5); I.a3Len->setVisible (sv && m == 5); I.bank->setVisible (sv && m == 5);
            I.eu.setVisible (sv && m == 6); I.ml.setVisible (sv && m == 7); I.mlLen->setVisible (sv && m == 7); I.gn.setVisible (sv && m == 8);
            I.vis (sv); I.tabSeq.on = sv && m < 9; for (int q = 0; q < 6; ++q) { I.tabFx[q].on = sv && m == kFxModes[q]; I.tabFx[q].repaint(); } I.tabSeq.repaint();
            resized(); repaint();
        }
    }

    void SeqArpPage::paint (juce::Graphics& g)
    {
        auto& I = *impl;
        if (I.inspView) { paintCard (g, I.insp.getBounds().toFloat()); return; }
        paintCard (g, I.arpRect.toFloat());
        g.setColour (red); g.setFont (impact (11.0f));
        g.drawText ("ARPEGGIATOR", I.arpRect.getX() + 10, I.arpRect.getY() + 4, 260, 16, juce::Justification::centredLeft);
        g.setColour (dim.withAlpha (0.8f)); g.setFont (font (8.5f));
        static const char* hint[15] = { "plays the held keys one after the other instead of as a chord", "", "", "", "", "TB-303 style pattern, up to 64 steps; the root is the last key pressed",
                                       "Euclidean rhythms: four lanes of different lengths play against each other (polyrhythm); the root is the last key pressed",
                                       "step sequencer with chords, velocity, length (over 100 % ties), probability and ratchets; the root is the last key pressed",
                                       "generative melodies in a scale (turing machine or random walk); the root is the last key pressed", "", "", "", "", "", "" };
        g.drawText (hint[I.mode == 0 ? 0 : I.mode], I.arpRect.getX() + 10, I.arpRect.getBottom() - 16, 700, 12, juce::Justification::centredLeft);
    }

    void SeqArpPage::resized()
    {
        auto& I = *impl;
        auto b = getLocalBounds();
        {
            auto tb = b.removeFromTop (22); b.removeFromTop (4);
            I.tabSeq.setBounds (tb.removeFromLeft (130)); tb.removeFromLeft (4); I.tabInsp.setBounds (tb.removeFromLeft (110)); tb.removeFromLeft (14); for (int q = 0; q < 6; ++q) { I.tabFx[q].setBounds (tb.removeFromLeft (q == 3 ? 90 : q >= 4 ? 96 : 76)); tb.removeFromLeft (4); }
        }
        I.rack->setVisible (! I.inspView);
        if (! I.inspView) { I.rack->setBounds (b.removeFromTop (22)); b.removeFromTop (4); }
        if (I.inspView) { I.insp.setBounds (b); I.arpRect = {}; return; }
        if (I.mode >= 9)   // Plinko / Bounce / Cellular: the whole page
        {
            I.arpRect = b; I.seq.setBounds ({});
            auto all = I.arpRect.reduced (12, 4); all.removeFromTop (18); all.removeFromBottom (16);
            auto edAll = all.removeFromBottom (all.getHeight() - 70); edAll.removeFromTop (2);
            (I.mode == 14 ? static_cast<juce::Component&> (I.lum) : I.mode == 13 ? static_cast<juce::Component&> (I.hnb) : I.mode == 12 ? static_cast<juce::Component&> (I.brd) : I.mode == 9 ? static_cast<juce::Component&> (I.plk) : I.mode == 10 ? static_cast<juce::Component&> (I.bnc) : static_cast<juce::Component&> (I.cel)).setBounds (edAll);
            auto rr = all; const int wd2[8] = { 1, 2, 2, 1, 2, 2, 2, 1 }; int tot2 = 0; for (int v : wd2) tot2 += v; int x2 = rr.getX();
            for (int k = 0; k < 8; ++k) { int ww = (int) ((float) rr.getWidth() * (float) wd2[k] / (float) tot2); const bool kn = k == 5 || k == 6; I.w[(size_t) k]->setBounds (x2 + 3, rr.getY(), ww - 6, kn ? 66 : 48); x2 += ww; }
            return;
        }
        I.arpRect = b.removeFromBottom (I.mode >= 5 ? juce::jmin (330, b.getHeight() * 11 / 20) : juce::jmin (130, b.getHeight() / 3));
        b.removeFromBottom (6);
        I.seq.setBounds (b);
        auto r = I.arpRect.reduced (12, 4); r.removeFromTop (18); r.removeFromBottom (16);
        if (I.mode >= 6)   // Euclid / Melodic / Generative editors below the arpeggiator controls
        {
            auto ed = r.removeFromBottom (r.getHeight() - 70); ed.removeFromTop (2);
            if (I.mode == 7) { auto lk = ed.removeFromRight (80); ed.removeFromRight (6); I.ml.setBounds (ed); I.mlLen->setBounds (lk.removeFromTop (70)); }
            else if (I.mode == 6) I.eu.setBounds (ed);
            else I.gn.setBounds (ed);
        }
        if (I.mode == 5)   // the pattern editor below the arpeggiator controls
        {
            auto ed = r.removeFromBottom (r.getHeight() - 70); ed.removeFromTop (2);
            I.bank->setBounds (ed.removeFromTop (20)); ed.removeFromTop (3);
            auto lk = ed.removeFromRight (80); ed.removeFromRight (6);
            I.a3.setBounds (ed); I.a3Len->setBounds (lk.removeFromTop (70));
            r.removeFromBottom (0);
        }
        const int wd[8] = { 1, 2, 2, 1, 2, 2, 2, 1 };    // relative widths: On, Mode, Octaves, Sync, Division, Rate, Gate, Latch
        int tot = 0; for (int v : wd) tot += v;
        int x = r.getX();
        for (int k = 0; k < 8; ++k)
        {
            int ww = (int) ((float) r.getWidth() * (float) wd[k] / (float) tot);
            const bool kn = k == 5 || k == 6;
            I.w[k]->setBounds (x + 3, r.getY(), ww - 6, kn ? r.getHeight() : juce::jmin (r.getHeight(), 48));
            x += ww;
        }
    }
}
