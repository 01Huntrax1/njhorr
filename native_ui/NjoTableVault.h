// Table vault: an explorer-style browser (folders of .wav files) for the LFO tables and for the Wavefilter / Shaper Table / Filter Table editors.
// Files live in <root>/Tables/<LFO|Wavefilter|Shaper|FilterTable>/**; a table is a wavetable file (frames of `frameLen` samples after each other,
// 256 for the LFO, 512 for the table editors).  Loading goes through the normal importers (LfoTables::importFile / SoundMemory::load), SAVE AS writes
// the current table as a mono float wav.  GUI-free: tested by native_ui/test/tablevault_test.cpp.
#pragma once
#include "NjoPresetBrowser.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <algorithm>

namespace njo::tablevault
{
    inline juce::File dir (const juce::File& root, const juce::String& sub) { return root.getChildFile ("Tables").getChildFile (sub); }

    // mono 32 bit float wav, frames one after the other
    inline bool writeWav (const juce::File& f, const std::vector<float>& data)
    {
        if (data.empty()) return false;
        f.getParentDirectory().createDirectory(); f.deleteFile();
        juce::WavAudioFormat wav; std::unique_ptr<juce::FileOutputStream> os (f.createOutputStream()); if (os == nullptr) return false;
        std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), 44100.0, 1, 32, {}, 0)); if (w == nullptr) return false;
        os.release();
        juce::AudioBuffer<float> b (1, (int) data.size()); std::copy (data.begin(), data.end(), b.getWritePointer (0));
        return w->writeFromAudioSampleBuffer (b, 0, (int) data.size());
    }

    // The importers read a wavetable file as frames of 4096 / 2048 samples (more would be ambiguous with a smaller frame size), so a table is written with its
    // frames stretched to dstLen by linear interpolation: cyclic = a looping cycle (LFO), else a curve with fixed end points (filter / shaper curves).
    inline std::vector<float> expandFrames (const std::vector<float>& d, int srcLen, int dstLen, bool cyclic)
    {
        const int n = srcLen > 0 ? (int) d.size() / srcLen : 0;
        std::vector<float> o ((size_t) n * (size_t) dstLen);
        for (int f = 0; f < n; ++f)
        {
            const float* s = d.data() + (size_t) f * (size_t) srcLen;
            for (int i = 0; i < dstLen; ++i)
            {
                const double x = cyclic ? (double) i * srcLen / dstLen : (double) i * (srcLen - 1) / (dstLen - 1);
                const int i0 = (int) x, i1 = cyclic ? (i0 + 1) % srcLen : juce::jmin (i0 + 1, srcLen - 1);
                o[(size_t) f * (size_t) dstLen + (size_t) i] = s[i0] + (s[i1] - s[i0]) * (float) (x - i0);
            }
        }
        return o;
    }

    inline std::vector<juce::String> folders (const juce::File& base)
    {
        std::vector<juce::String> r;
        for (auto& d : base.findChildFiles (juce::File::findDirectories, true)) r.push_back (d.getRelativePathFrom (base).replace ("\\", "/"));
        std::sort (r.begin(), r.end()); return r;
    }

    inline std::vector<pbrowse::Item> list (const juce::File& base)
    {
        std::vector<pbrowse::Item> L;
        for (auto& f : base.findChildFiles (juce::File::findFiles, true, "*.wav;*.aif;*.aiff;*.flac"))
        {
            auto rel = f.getRelativePathFrom (base).replace ("\\", "/");
            L.push_back ({ rel, f.getFileNameWithoutExtension(), rel.contains ("/") ? rel.upToLastOccurrenceOf ("/", false, false) : juce::String(), true });
        }
        std::sort (L.begin(), L.end(), [] (auto& a, auto& b) { return a.group == b.group ? a.name.compareNatural (b.name) < 0 : a.group.compareNatural (b.group) < 0; });
        return L;
    }

    struct Hooks
    {
        std::function<bool (const juce::File&)> load;               // puts the file into the editor / LFO
        std::function<std::vector<float>()> current;                // the current table (frames after each other); empty = nothing to save
    };

    // the browser source for one kind of table (sub = folder name, key = state section of the browser)
    inline pbrowse::Source makeSource (const juce::File& root, const juce::String& sub, const juce::String& title, const juce::String& key, Hooks h)
    {
        auto base = dir (root, sub); base.createDirectory();
        pbrowse::Source s; s.key = key; s.title = title; s.root = root; s.tree = true; s.defaultName = "My table";
        s.folders = [base] { return folders (base); };
        s.list = [base] { return list (base); };
        s.apply = [base, h] (const pbrowse::Item& it) { auto f = base.getChildFile (it.id); return f.existsAsFile() && h.load && h.load (f); };
        s.saveAs = [base, h] (const juce::String& n, const juce::String& group)
        {
            auto nn = juce::File::createLegalFileName (n.trim()); if (nn.isEmpty() || group.contains ("..") || ! h.current) return;
            auto d = group.isEmpty() ? base : base.getChildFile (group);
            writeWav (d.getChildFile (nn + ".wav"), h.current());
        };
        s.rename = [base] (const pbrowse::Item& it, const juce::String& n)
        {
            auto f = base.getChildFile (it.id); auto nn = juce::File::createLegalFileName (n.trim());
            return nn.isNotEmpty() && f.existsAsFile() && f.moveFileTo (f.getSiblingFile (nn + f.getFileExtension()));
        };
        s.remove = [base] (const pbrowse::Item& it) { auto f = base.getChildFile (it.id); return f.existsAsFile() && f.moveToTrash(); };
        s.move = [base] (const pbrowse::Item& it, const juce::String& folder)
        {
            if (folder.contains ("..")) return false;
            auto f = base.getChildFile (it.id); auto d = folder.isEmpty() ? base : base.getChildFile (folder);
            return f.existsAsFile() && d.createDirectory() && f.moveFileTo (d.getChildFile (f.getFileName()));
        };
        s.reveal = [base] { base.revealToUser(); };
        s.moreLabel = "ADD..."; s.more = [base]
        {
            auto ch = std::make_shared<juce::FileChooser> ("Add table files to the vault", juce::File(), "*.wav;*.aif;*.aiff;*.flac");
            ch->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems,
                             [ch, base] (const juce::FileChooser& fc)
                             {
                                 auto d = base.getChildFile ("User"); d.createDirectory();
                                 for (auto& f : fc.getResults()) if (f.existsAsFile()) f.copyFileTo (d.getNonexistentChildFile (f.getFileNameWithoutExtension(), f.getFileExtension()));
                             });
        };
        return s;
    }
}
