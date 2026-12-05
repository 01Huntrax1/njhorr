// Factory wavetables: generated in code (port of tools/wavetables/build_factory.py) and written once into <root>/Wavetables/Factory.
#pragma once
#include <juce_core/juce_core.h>
#include <vector>

namespace njo
{
    struct FactoryTable { juce::String name; std::vector<float> samples; };   // mono, frames of 2048 samples, each frame normalized to a peak of 0.97

    std::vector<FactoryTable> makeFactoryWavetables();

    // Writes the 16 bit WAV files into <root>/Wavetables/Factory the first time (a marker file remembers it, so files the user
    // deleted do not come back). Returns the number of files written.
    int installFactoryWavetables (const juce::File& root);

    // Factory samples: drums, bass hits, tonal one shots, pads, FX - synthesised in code (no recordings), mono 16 bit / 44.1 kHz.
    struct FactorySample { juce::String folder, name; std::vector<float> samples; };
    std::vector<FactorySample> makeFactorySamples();
    // Writes them into <root>/Samples/Factory/<Folder>/ the first time (marker file .factory-1). Returns the number of files written.
    int installFactorySamples (const juce::File& root);

    // Writes the factory presets (NjoFactoryPresets.h) into <root>/Presets/Factory/<Folder>/ the first time (marker file .factory-1, like the wavetables). Returns the number of files written.
    int installFactoryPresets (const juce::File& root);

    // Factory SoundFonts: single presets of GeneralUser GS cut into small .sf2 files (NjoSfData.h) -> <root>/SoundFonts/Factory/<Folder>/<Name>.sf2 the first time
    // (marker .factory-1 holds the count of the list). Returns the number of files written; 0 when the build has no SoundFont data (NJO_NO_SFDATA).
    int installFactorySoundFonts (const juce::File& root);

    // Recorded factory samples: 213 one shots, CC0 recordings and our own 909-style synthesis (kicks, snares, claps, hats, toms, cymbals, percussion, congas, found sounds, ...; NjoRecData.h) -> <root>/Samples/Factory/Recorded/<Category>/<Name>.wav
    // the first time (marker .factory-1 in that folder holds the count). Returns the number of files written; 0 without the data (NJO_NO_SFDATA).
    int installFactoryRecordings (const juce::File& root);
}
