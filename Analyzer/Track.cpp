#include "Track.h"
#include "SeparatorResources.h"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

/**
 * Creates a Track by separating and analyzing a WAV file.
 * TrackAnalysis supplies the cancel function so the job can stop when requested.
 */
Track::Track(const juce::File& referenceFile, std::function<bool()> cancel)
    : shouldCancel{std::move(cancel)}
{
    // Send the full WAV file to ProWav to be analyzed.
    fullMix = ProWav{referenceFile};
    // Separate the main sources and get the folder containing their WAV files.
    juce::File stemDirectory{separateAudio(referenceFile)};
    // Find the drum stem produced by the first separator.
    juce::File drumFile{stemDirectory.getChildFile("drums.wav")};
    // Split that drum stem into its individual parts.
    separateDrums(drumFile);

    // Load the separated stems and calculate their measurements.
    loadStems(stemDirectory);
}

// Reuse existing stems without running the separation models again.
Track::Track(const juce::File& referenceFile, const juce::File& stemDirectory)
{
    fullMix = ProWav{referenceFile};
    loadStems(stemDirectory);
}

const ProWav& Track::getStem(Stem stem) const
{
    switch (stem)
    {
        case Stem::fullMix: return fullMix;
        case Stem::vocals: return vocals;
        case Stem::bass: return bass;
        case Stem::other: return other;
        case Stem::drums: return drums.fullMix;
        case Stem::crash: return drums.crash;
        case Stem::hiHat: return drums.hiHat;
        case Stem::kick: return drums.kick;
        case Stem::ride: return drums.ride;
        case Stem::snare: return drums.snare;
        case Stem::toms: return drums.toms;
    }
    throw std::invalid_argument("Unknown stem");
}

juce::String Track::getStemName(Stem stem)
{
    switch (stem)
    {
        case Stem::fullMix: return "Full mix";
        case Stem::vocals: return "Vocals";
        case Stem::bass: return "Bass";
        case Stem::other: return "Other";
        case Stem::drums: return "Drums";
        case Stem::crash: return "Crash";
        case Stem::hiHat: return "Hi-hat";
        case Stem::kick: return "Kick";
        case Stem::ride: return "Ride";
        case Stem::snare: return "Snare";
        case Stem::toms: return "Toms";
    }
    throw std::invalid_argument("Unknown stem");
}

double Track::getRatioDb(const ProWav& source, const ProWav& reference) const
{
    requireAnalyzed(source);
    requireAnalyzed(reference);
    // A finite ratio requires nonzero power in both sources.
    if (source.getMeanSquarePower() <= 0.0 || reference.getMeanSquarePower() <= 0.0
        || !std::isfinite(source.getMeanSquarePower())
        || !std::isfinite(reference.getMeanSquarePower()))
    {
        throw std::runtime_error("Ratio requires two analyzed, non-silent ProWavs with finite power");
    }

    return source.getRmsDbFS() - reference.getRmsDbFS();
}

double Track::getStemToMixRatioDb(Stem stem) const
{
    return getRatioDb(getStem(stem), fullMix);
}

double Track::getRelativeLoudnessDb(Stem stem, Stem anchor) const
{
    return getRatioDb(getStem(stem), getStem(anchor));
}

double Track::getEnergyShare(Stem stem) const
{
    if (stem == Stem::fullMix)
        throw std::invalid_argument("Choose a stem, not the full mix");
    // Keep main stems and drum parts in separate groups to avoid counting drums twice.
    const auto group{getStemGroup(isDrumPart(stem))};
    double totalPower{};
    for (Stem member : group)
    {
        const ProWav& audio{getStem(member)};
        requireAnalyzed(audio);
        totalPower += audio.getMeanSquarePower();
    }
    if (!std::isfinite(totalPower) || totalPower <= 0.0)
        throw std::runtime_error("Energy share is undefined for an all-silent group");
    return 100.0 * getStem(stem).getMeanSquarePower() / totalPower;
}

std::vector<Track::StemLoudness> Track::getLoudnessRanking(bool drumParts) const
{
    std::vector<StemLoudness> ranking{};
    for (Stem stem : getStemGroup(drumParts))
    {
        const ProWav& audio{getStem(stem)};
        requireAnalyzed(audio);
        double loudness{audio.getIntegratedLUFS()};
        if (std::isnan(loudness) || loudness == std::numeric_limits<double>::infinity())
            throw std::runtime_error("Invalid LUFS measurement");
        ranking.push_back({stem, getStemName(stem), loudness});
    }
    // Stable ordering keeps ties predictable. Negative infinity sorts last.
    std::stable_sort(ranking.begin(), ranking.end(),
        [](const StemLoudness& a, const StemLoudness& b)
        { return a.integratedLUFS > b.integratedLUFS; });
    return ranking;
}

std::vector<Track::StemDelta> Track::getStemDeltas(const Track& reference, bool drumParts) const
{
    // Compare matching stems; a positive difference means this Track is louder.
    std::vector<StemDelta> deltas{};
    for (Stem stem : getStemGroup(drumParts))
    {
        const ProWav& source{getStem(stem)};
        const ProWav& otherTrack{reference.getStem(stem)};
        requireAnalyzed(source);
        requireAnalyzed(otherTrack);
        std::optional<double> delta{};
        if (source.getMeanSquarePower() > 0.0 && otherTrack.getMeanSquarePower() > 0.0)
            delta = getRatioDb(source, otherTrack);
        deltas.push_back({stem, getStemName(stem), delta});
    }
    return deltas;
}

void Track::requireAnalyzed(const ProWav& audio)
{
    if (!audio.isAnalyzed() || !std::isfinite(audio.getMeanSquarePower())
        || audio.getMeanSquarePower() < 0.0)
        throw std::runtime_error("Comparison requires analyzed audio with finite power");
}

bool Track::isDrumPart(Stem stem)
{
    return stem == Stem::crash || stem == Stem::hiHat || stem == Stem::kick
        || stem == Stem::ride || stem == Stem::snare || stem == Stem::toms;
}

std::vector<Track::Stem> Track::getStemGroup(bool drumParts)
{
    if (drumParts)
        return {Stem::crash, Stem::hiHat, Stem::kick, Stem::ride, Stem::snare, Stem::toms};
    return {Stem::vocals, Stem::bass, Stem::other, Stem::drums};
}

void Track::loadStems(const juce::File& directory)
{
    checkCancelled();
    vocals = ProWav{directory.getChildFile("vocals.wav")};
    bass = ProWav{directory.getChildFile("bass.wav")};
    other = ProWav{directory.getChildFile("other.wav")};
    drums.fullMix = ProWav{directory.getChildFile("drums.wav")};
    const juce::File drumDirectory{directory.getChildFile("drum_stems")};
    checkCancelled();
    drums.crash = ProWav{drumDirectory.getChildFile("crash.wav")};
    drums.hiHat = ProWav{drumDirectory.getChildFile("hi_hat.wav")};
    drums.kick = ProWav{drumDirectory.getChildFile("kick.wav")};
    drums.ride = ProWav{drumDirectory.getChildFile("ride.wav")};
    drums.snare = ProWav{drumDirectory.getChildFile("snare.wav")};
    drums.toms = ProWav{drumDirectory.getChildFile("toms.wav")};
    // Allow one millisecond of resampling/rounding difference.
    for (bool drumParts : {false, true})
        for (Stem stem : getStemGroup(drumParts))
            if (std::abs(getStem(stem).getDurationSeconds() - fullMix.getDurationSeconds()) > 0.001)
                throw std::runtime_error("Stems must cover the same time window as the mix");
}

/**
 * Runs the general stem separator and returns the folder containing its output.
 */
juce::File Track::separateAudio(const juce::File& referenceFile)
{
    // Find the packaged general stem separator.
    juce::File separatorFile{SeparatorResources::getTool("demucs-onnx")};
    // Find its model file.
    juce::File modelFile{SeparatorResources::getModel("htdemucs.onnx")};
    // Get the application's output folder for separated stems.
    juce::File outputRoot{SeparatorResources::getOutputRoot()};
    // Check that both files exist before starting separation.
    if (!separatorFile.existsAsFile() || !modelFile.existsAsFile())
    {
        throw std::runtime_error("Couldn't find the stem separator or model file");
    }

    // A separate folder for every run avoids overwriting earlier stems.
    juce::File outputDirectory{outputRoot.getChildFile(juce::Uuid{}.toString())};
    if (outputDirectory.createDirectory().failed())
    {
        throw std::runtime_error("Couldn't create the stem output directory");
    }
    // Command line arguments to call the general stem separator.
    juce::StringArray arguments{
        separatorFile.getFullPathName(),
        referenceFile.getFullPathName(),
        "-m", modelFile.getFullPathName(),
        "-o", outputDirectory.getFullPathName(),
        "--overlap", "0"
    };

    runSeparator(arguments);

    // Demucs adds a folder named after the input file, without its extension.
    juce::File stemDirectory{
        outputDirectory.getChildFile(referenceFile.getFileNameWithoutExtension())
    };
    for (const auto* name : {"vocals.wav", "bass.wav", "other.wav", "drums.wav"})
    {
        if (!stemDirectory.getChildFile(name).existsAsFile())
        {
            throw std::runtime_error("Stem separator did not produce all four stems");
        }
    }
    return stemDirectory;
}

/**
 * Runs the drum separator on drums.wav and checks that all six parts were written.
 */
juce::File Track::separateDrums(const juce::File& drumFile)
{
    juce::File separatorFile{SeparatorResources::getTool("drumsep-onnx")};
    juce::File modelFile{SeparatorResources::getModel("mdx23c_drumsep.onnx")};
    // The main separation already created a unique folder for this Track.
    juce::File outputDirectory{drumFile.getParentDirectory().getChildFile("drum_stems")};

    if (!separatorFile.existsAsFile() || !modelFile.existsAsFile())
    {
        throw std::runtime_error("Couldn't find the drum separator or model file");
    }

    juce::StringArray arguments{
        separatorFile.getFullPathName(),
        drumFile.getFullPathName(),
        "-m", modelFile.getFullPathName(),
        "-o", outputDirectory.getFullPathName(),
        "--overlap", "1"
    };

    runSeparator(arguments);

    for (const auto* name : {"crash.wav", "hi_hat.wav", "kick.wav", "ride.wav", "snare.wav", "toms.wav"})
    {
        if (!outputDirectory.getChildFile(name).existsAsFile())
        {
            throw std::runtime_error("Drum separator did not produce all six stems");
        }
    }
    return outputDirectory;
}

void Track::checkCancelled() const
{
    if (shouldCancel && shouldCancel())
        throw std::runtime_error("Analysis cancelled");
}

void Track::runSeparator(const juce::StringArray& arguments) const
{
    checkCancelled();
    juce::ChildProcess separator{};
    // Start without capturing output so a full output pipe cannot block the helper.
    if (!separator.start(arguments, 0))
        throw std::runtime_error("Couldn't start separator: " + arguments[0].toStdString());
    while (!separator.waitForProcessToFinish(100))
    {
        // Check for cancellation while the helper is running, then wait for it to stop.
        if (shouldCancel && shouldCancel())
        {
            separator.kill();
            separator.waitForProcessToFinish(-1);
            throw std::runtime_error("Analysis cancelled");
        }
    }
    checkCancelled();
    if (separator.getExitCode() != 0)
        throw std::runtime_error("Separator failed (exit " + std::to_string(separator.getExitCode())
            + "). Check available memory and that the packaged models/runtime are installed.");
}
