#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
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

    // Empty placeholder; measurements are not valid until audio is analyzed.
    ProWav();

    explicit ProWav(const juce::File& file);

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

    void calculatePeak(const juce::AudioBuffer<float>& audioBuffer);

    void calculateRMS(const juce::AudioBuffer<float>& audioBuffer, bool stereo);

    void calculateLoudness(const juce::AudioBuffer<float>& audioBuffer, double sampleRate, bool stereo);

    void loadAudio(const juce::File& file);
};
