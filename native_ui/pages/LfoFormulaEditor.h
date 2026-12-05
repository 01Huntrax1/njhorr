// Formula page of the LFOs: type a formula of x (cycle phase 0..1), t (= 2 pi x), m (morph over the frames) and four parameters a..d, see it on a coordinate
// system, and APPLY it as the wavetable of the selected LFO (wave "Table": 1-16 frames of 256 points, so a formula with m is an animated LFO that the
// LFO position knob scans). Formula evaluator: native_ui/NjoExpr.h.
#pragma once
#include "../NjoPages.h"

namespace njo
{
    class LfoFormulaEditor : public juce::Component
    {
    public:
        explicit LfoFormulaEditor (Ctx&);
        ~LfoFormulaEditor() override;
        void open();
        std::function<void()> onClose;
        void paint (juce::Graphics&) override;
        void resized() override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseExit (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        // the same as typing the formula, setting the options and pressing APPLY (used by the tests)
        void setFormula (const juce::String& text, int frames = 1, bool normalize = false, bool removeDc = false);
        bool apply();
        struct Impl; std::unique_ptr<Impl> impl;
        static std::vector<std::vector<float>> render (const std::string& formula, int frames, const float params[4], bool normalize, bool removeDc, std::string& error);
        struct Preset { const char* name; const char* formula; int frames; bool normalize; bool removeDc; };
        static const std::vector<Preset>& presets();
    };
}
