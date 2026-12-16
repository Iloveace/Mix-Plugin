#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include <limits>
#include <vector>

class ProWav
{
public:
    struct MomentaryLoudness
    {
        // End of the preceding 400 ms measurement window, relative to file start.
        double timeSeconds{};
        double lufs{};
    };

    struct ShortTermLoudness
    {
        // End of the preceding 3 s measurement window, relative to file start.
        double timeSeconds{};
        double lufs{};
        // Highest true peak inside the same 3 s window. Peak minus loudness of the same
        // window is the PSR (peak-to-short-term-loudness ratio), a micro-dynamics measure.
        double truePeakDbTP{};
    };

    // Empty placeholder; measurements are not valid until audio is analyzed.
    ProWav();

    explicit ProWav(const juce::File& file);

    // Measure audio that is already in memory (e.g. the plugin's recording buffer).
    // Uses the first numSamples of up to 2 channels. Same measurements as the file version.
    ProWav(const juce::AudioBuffer<float>& audio, int numSamples, double sampleRate);

    bool isAnalyzed() const;
    double getDurationSeconds() const;
    int getNumChannels() const;
    const juce::File& getFile() const;
    double getSampleRate() const;

    double getPeakDbFS() const;
    double getRmsDbFS() const;
    double getMeanSquarePower() const;
    double getIntegratedLUFS() const;
    double getTruePeakDbTP() const;
    const std::vector<MomentaryLoudness>& getMomentaryLoudness() const;

    // Loudness Range (LRA) in LU, EBU Tech 3342: the spread of short-term loudness.
    // NaN when the audio is shorter than one 3 s short-term window.
    double getLoudnessRange() const;
    // One reading per 100 ms once 3 s of audio are available.
    const std::vector<ShortTermLoudness>& getShortTermLoudness() const;

private:
    juce::File sourceFile{};
    double sampleRate{};
    bool analyzed{};
    double durationSeconds{};
    int channels{};
    float overallPeak{};
    double peakDbFS{};
    double rmsDbFS{};
    double meanSquarePower{};
    double integratedLUFS{};
    double truePeakDbTP{};
    std::vector<MomentaryLoudness> momentaryLoudness{};
    double loudnessRange{std::numeric_limits<double>::quiet_NaN()};
    std::vector<ShortTermLoudness> shortTermLoudness{};

    void calculatePeak(const juce::AudioBuffer<float>& audioBuffer);

    void calculateRMS(const juce::AudioBuffer<float>& audioBuffer, bool stereo);

    void calculateLoudness(const juce::AudioBuffer<float>& audioBuffer, double sampleRate, bool stereo);

    void loadAudio(const juce::File& file);

    void analyzeBuffer(const juce::AudioBuffer<float>& audioBuffer, double sampleRate);
};
