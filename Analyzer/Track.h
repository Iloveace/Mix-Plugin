#pragma once

#include "ProWav.h"
#include <optional>
#include <functional>
#include <vector>

/*
   Represents a full "Track" that holds
   stems made of ProWav types while also providing
   comparative analysis on said stems. */
class Track
{
public:
    enum class Stem { fullMix, vocals, bass, other, drums, crash, hiHat, kick, ride, snare, toms };

    struct StemLoudness
    {
        Stem stem{};
        juce::String name;
        double integratedLUFS{};
    };

    struct StemDelta
    {
        Stem stem{};
        juce::String name;
        // No finite dB difference exists when either stem is silent.
        std::optional<double> rmsDb;
    };

    // Separation waits for an external program; construct on a worker thread.
    explicit Track(const juce::File& referenceFile,
                   std::function<bool()> shouldCancel = {});

    // Reuse existing separated WAVs, including the drum_stems subdirectory.
    Track(const juce::File& referenceFile, const juce::File& stemDirectory);

    const ProWav& getStem(Stem stem) const;

    static juce::String getStemName(Stem stem);

    // Positive means source has a higher RMS level than reference.
    double getRatioDb(const ProWav& source, const ProWav& reference) const;

    double getStemToMixRatioDb(Stem stem) const;

    double getRelativeLoudnessDb(Stem stem, Stem anchor) const;

    // Four main stems sum to 100%; the six drum parts have their own total.
    // This is share of summed stem power, not percentage of measured mix power.
    double getEnergyShare(Stem stem) const;

    std::vector<StemLoudness> getLoudnessRanking(bool drumParts = false) const;

    // Absolute RMS differences: this Track minus reference, for matching stems.
    std::vector<StemDelta> getStemDeltas(const Track& reference, bool drumParts = false) const;

private:
    void checkCancelled() const;
    void runSeparator(const juce::StringArray& arguments) const;
    std::function<bool()> shouldCancel{};
    static void requireAnalyzed(const ProWav& audio);

    static bool isDrumPart(Stem stem);

    static std::vector<Stem> getStemGroup(bool drumParts);

    void loadStems(const juce::File& directory);

    juce::File separateAudio(const juce::File& referenceFile);

    juce::File separateDrums(const juce::File& drumFile);

    struct DrumStems
    {
        ProWav fullMix{};
        ProWav crash{};
        ProWav hiHat{};
        ProWav kick{};
        ProWav ride{};
        ProWav snare{};
        ProWav toms{};
    };

    // Start empty, then receive analyzed audio in the constructor.
    ProWav fullMix{};
    ProWav vocals{};
    ProWav bass{};
    ProWav other{};
    DrumStems drums{};
};
