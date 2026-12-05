// Factory wavetables: the C++ generator must match tools/wavetables/build_factory.py (wavetables/Factory/*.wav) and the installer must run once.
//   g++ ... native_ui/NjoFactory.cpp native_ui/test/factory_test.cpp <juce objects> && ./a.out wavetables/Factory
#include "../NjoFactory.h"
#include "../NjoSf2.h"
#include "../NjoSfData.h"
#include "../NjoRecData.h"
#include "../NjoFactoryPresets.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <cstdio>

static int fails = 0;
static const int SAMPLES = 115;   // all factory samples
#define CHECK(c) do { if (! (c)) { std::printf ("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)

int main (int argc, char** argv)
{
    juce::File ref (argc > 1 ? argv[1] : "wavetables/Factory");
    auto tables = njo::makeFactoryWavetables();
    CHECK (tables.size() == 104);   // 14 of the first version (python reference files) + 26 of the second + 64 of the AKWF collection
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    for (auto& t : tables)
    {
        if (&t - &tables[0] >= 14)   // set 2: no reference, look at the data
        {
            double pk = 0, diff = 0; bool finite = true; const size_t fr = t.samples.size() / 2048;
            for (size_t i = 0; i < t.samples.size(); ++i) { if (! std::isfinite (t.samples[i])) finite = false; pk = std::max (pk, (double) std::abs (t.samples[i])); }
            for (size_t i = 0; i < 2048 && fr > 1; ++i) diff = std::max (diff, (double) std::abs (t.samples[i] - t.samples[(fr - 1) * 2048 + i]));
            std::printf ("%-18s frames %3d  peak %.3f  first-last %.3f\n", t.name.toRawUTF8(), (int) fr, pk, diff);
            const bool akwf = (&t - &tables[0]) >= 40;   // the AKWF cycles: families of 4 to 32 frames, a few of them hardly change
            CHECK (finite && pk > 0.85 && pk < 1.0 && t.samples.size() % 2048 == 0 && fr >= (akwf ? 4u : 16u) && fr <= 128 && (akwf || diff > 0.02));   // the frames really change
            continue;
        }
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (ref.getChildFile (t.name + ".wav")));
        CHECK (r != nullptr);
        if (! r) continue;
        CHECK ((size_t) r->lengthInSamples == t.samples.size());
        CHECK (t.samples.size() % 2048 == 0 && t.samples.size() / 2048 <= 128);
        juce::AudioBuffer<float> b (1, (int) r->lengthInSamples);
        r->read (&b, 0, (int) r->lengthInSamples, 0, true, false);
        double worst = 0;
        for (size_t i = 0; i < t.samples.size(); ++i) worst = std::max (worst, (double) std::abs (b.getSample (0, (int) i) - t.samples[i]));
        std::printf ("%-18s frames %3d  max diff vs python %.6f\n", t.name.toRawUTF8(), (int) (t.samples.size() / 2048), worst);
        CHECK (worst < 4.0 / 32768);   // 16 bit rounding
    }

    auto root = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("njo_factory_test_" + juce::String (juce::Random::getSystemRandom().nextInt()));
    CHECK (njo::installFactoryWavetables (root) == 104);
    auto dir = root.getChildFile ("Wavetables/Factory");
    CHECK (root.getChildFile ("Wavetables/User").isDirectory());
    CHECK (dir.getChildFile ("Modulated/PWM.wav").existsAsFile() && dir.getChildFile ("Harmonic/Vowels.wav").getSize() == 33 * 2048 * 2 + 44);
    dir.getChildFile ("Modulated/PWM.wav").deleteFile();
    CHECK (njo::installFactoryWavetables (root) == 0 && ! dir.getChildFile ("Modulated/PWM.wav").existsAsFile());
    // an installation of version 1 (flat files, one deleted): the files move into the folders, the deleted one stays deleted
    {
        auto r2 = root.getChildFile ("v1"); auto d2 = r2.getChildFile ("Wavetables/Factory"); d2.createDirectory();
        d2.getChildFile ("Organ.wav").replaceWithText ("x"); d2.getChildFile ("Saw to Square.wav").replaceWithText ("y"); d2.getChildFile (".factory-1").replaceWithText ("m");
        CHECK (njo::installFactoryWavetables (r2) == 90);   // the moved files are not new, the 90 of sets 2 and 3 are
        CHECK (d2.getChildFile ("Harmonic/Organ.wav").getSize() == 1 && d2.getChildFile ("Basic/Saw to Square.wav").existsAsFile() && ! d2.getChildFile ("Organ.wav").existsAsFile() && ! d2.getChildFile ("Basic/Sine to Saw.wav").existsAsFile());
    }   // a deleted file stays deleted
    // installation of the first marker (no number): the 26 new tables are added, the deleted PWM stays deleted
    {
        auto r3 = root.getChildFile ("m1"); auto d3 = r3.getChildFile ("Wavetables/Factory"); d3.createDirectory();
        d3.getChildFile (".factory-2").replaceWithText ("factory wavetables installed; delete this file to install them again\n");
        CHECK (njo::installFactoryWavetables (r3) == 90 && ! d3.getChildFile ("Modulated/PWM.wav").existsAsFile() && d3.getChildFile ("Modulated/Ring Mod.wav").existsAsFile() && d3.getChildFile ("Digital/Noise Cycles.wav").existsAsFile());
        CHECK (njo::installFactoryWavetables (r3) == 0);
    }
    // factory samples
    {
        auto samples = njo::makeFactorySamples();
        CHECK (samples.size() == SAMPLES);
        for (auto& f : samples)
        {
            double pk = 0, e = 0; bool finite = true; const size_t n = f.samples.size();
            for (float v : f.samples) { if (! std::isfinite (v)) finite = false; pk = std::max (pk, (double) std::abs (v)); e += (double) v * v; }
            const double rms = std::sqrt (e / (double) std::max<size_t> (1, n)), sec = (double) n / 44100.0;
            // the last 2 ms must be silent
            double tail = 0; for (size_t i = n - 88; i < n; ++i) tail = std::max (tail, (double) std::abs (f.samples[i]));
            std::printf ("%-28s %-18s %.2fs peak %.2f rms %.3f tail %.3f\n", f.folder.toRawUTF8(), f.name.toRawUTF8(), sec, pk, rms, tail);
            CHECK (finite && pk > 0.6 && pk < 0.95 && rms > 0.01 && sec > 0.1 && sec < 7.0);
            CHECK (tail < 0.02);   // ends silent: no click
        }
        CHECK (njo::installFactorySamples (root) == SAMPLES);
        CHECK (root.getChildFile ("Samples/Factory/Drums/Kick/808 Kick.wav").existsAsFile());
        CHECK (njo::installFactorySamples (root) == 0);
        {   // an installation of the first set (47 samples, marker .factory-1): only the later ones are added, deleted ones stay deleted
            auto r3 = root.getChildFile ("v1s"); auto d3 = r3.getChildFile ("Samples/Factory"); d3.createDirectory(); d3.getChildFile (".factory-1").replaceWithText ("m");
            CHECK (njo::installFactorySamples (r3) == SAMPLES - 47);
            CHECK (! d3.getChildFile ("Drums/Kick/808 Kick.wav").existsAsFile() && d3.getChildFile ("Drums/Kick/Boom Kick.wav").existsAsFile());
            CHECK (njo::installFactorySamples (r3) == 0);
        }
    }
    {   // factory SoundFonts: every file opens, has one preset that builds; installed once; a smaller marker installs only the rest
        const int N = njo::sfdata::kFontCount;
        CHECK (N == 32);
        CHECK (njo::installFactorySoundFonts (root) == N);
        CHECK (njo::installFactorySoundFonts (root) == 0);
        CHECK (root.getChildFile ("SoundFonts/User").isDirectory());
        int ok = 0;
        for (int i = 0; i < N; ++i)
        {
            auto f = root.getChildFile ("SoundFonts/Factory").getChildFile (njo::sfdata::kFonts[i].folder).getChildFile (juce::String (njo::sfdata::kFonts[i].name) + ".sf2");
            njo::sf2::File sf; juce::String err; njo::sf2::Built b;
            if (f.existsAsFile() && sf.open (f, err) && sf.presets().size() == 1 && sf.build (sf.defaultPreset(), b, err) && b.zones > 0 && b.data.size() > 100) ++ok;
            else std::printf ("bad soundfont %s: %s\n", f.getFullPathName().toRawUTF8(), err.toRawUTF8());
        }
        CHECK (ok == N);
        auto r4 = root.getChildFile ("sf4"); auto d4 = r4.getChildFile ("SoundFonts/Factory"); d4.createDirectory(); d4.getChildFile (".factory-1").replaceWithText ("30\n");
        CHECK (njo::installFactorySoundFonts (r4) == 2);
        CHECK (njo::installFactorySoundFonts (r4) == 0);
    }
    {   // recorded factory samples: valid 16 bit mono WAVs, installed once, partial marker
        const int N = njo::recdata::kRecCount;
        CHECK (N == 213);
        CHECK (njo::installFactoryRecordings (root) == N);
        CHECK (njo::installFactoryRecordings (root) == 0);
        juce::AudioFormatManager fm; fm.registerBasicFormats(); int ok = 0;
        for (int i = 0; i < N; ++i)
        {
            auto f = root.getChildFile ("Samples/Factory/Recorded").getChildFile (njo::recdata::kRecs[i].folder).getChildFile (juce::String (njo::recdata::kRecs[i].name) + ".wav");
            std::unique_ptr<juce::AudioFormatReader> rd (f.existsAsFile() ? fm.createReaderFor (f) : nullptr);
            if (rd && rd->numChannels == 1 && rd->sampleRate == 44100.0 && rd->lengthInSamples > 400 && rd->lengthInSamples < 44100 * 6) ++ok; else std::printf ("bad sample %s\n", f.getFullPathName().toRawUTF8());
        }
        CHECK (ok == N);
        auto r5 = root.getChildFile ("rec5"); auto d5 = r5.getChildFile ("Samples/Factory/Recorded"); d5.createDirectory(); d5.getChildFile (".factory-1").replaceWithText ("180\n");
        CHECK (njo::installFactoryRecordings (r5) == N - 180);
    }
    {   // factory presets: all installed once; the first version's marker (no number) installs only the ones after the first 13
        const int N = (int) std::size (njo::kFactoryPresets);
        CHECK (N == 62);
        CHECK (njo::installFactoryPresets (root) == N);
        CHECK (njo::installFactoryPresets (root) == 0);
        auto r6 = root.getChildFile ("pre6"); auto d6 = r6.getChildFile ("Presets/Factory"); d6.createDirectory(); d6.getChildFile (".factory-1").replaceWithText ("factory presets installed; delete this file to install them again\n");
        CHECK (njo::installFactoryPresets (r6) == N - 13);
    }
    root.deleteRecursively();
    std::printf (fails ? "FAILED\n" : "ALL OK\n");
    return fails ? 1 : 0;
}
