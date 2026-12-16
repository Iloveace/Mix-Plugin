#include "ProWav.h"

#include <ebur128.h>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <memory>
#include <stdexcept>

namespace
{
struct Ebur128Deleter
{
    void operator()(ebur128_state* state) const
    {
        ebur128_destroy(&state);
    }
};
}

ProWav::ProWav() = default;

ProWav::ProWav(const juce::File& file)
{
    loadAudio(file);
}

bool ProWav::isAnalyzed() const
{
    return analyzed;
}

const juce::File& ProWav::getFile() const { return sourceFile; }
double ProWav::getSampleRate() const { return sampleRate; }

double ProWav::getDurationSeconds() const
{
    return durationSeconds;
}

int ProWav::getNumChannels() const
{
    return channels;
}

double ProWav::getPeakDbFS() const
{
    return peakDbFS;
}

double ProWav::getRmsDbFS() const
{
    return rmsDbFS;
}

double ProWav::getMeanSquarePower() const
{
    return meanSquarePower;
}

double ProWav::getIntegratedLUFS() const
{
    return integratedLUFS;
}

double ProWav::getTruePeakDbTP() const
{
    return truePeakDbTP;
}

const std::vector<ProWav::MomentaryLoudness>& ProWav::getMomentaryLoudness() const
{
    return momentaryLoudness;
}

void ProWav::calculatePeak(const juce::AudioBuffer<float>& audioBuffer)
{
    overallPeak = audioBuffer.getMagnitude(0, audioBuffer.getNumSamples());
    peakDbFS = juce::Decibels::gainToDecibels(overallPeak);
}

void ProWav::calculateRMS(const juce::AudioBuffer<float>& audioBuffer, bool stereo)
{
    const int numSamples{audioBuffer.getNumSamples()};
    float leftRMS{audioBuffer.getRMSLevel(0, 0, numSamples)};
    meanSquarePower = leftRMS * leftRMS;

    if (stereo)
    {
        float rightRMS{audioBuffer.getRMSLevel(1, 0, numSamples)};
        // Average both channel powers for stereo.
        meanSquarePower = (leftRMS * leftRMS + rightRMS * rightRMS) / 2.0f;
        std::cout << "RightChannelRMS: " << rightRMS << '\n';
    }
    double overallRMS{std::sqrt(meanSquarePower)};
    if (!std::isfinite(meanSquarePower))
        throw std::runtime_error("Audio contains invalid samples");
    rmsDbFS = overallRMS > 0.0 ? 20.0 * std::log10(overallRMS)
                              : -std::numeric_limits<double>::infinity();
    std::cout << (stereo ? "LeftChannelRMS: " : "Mono RMS: ") << leftRMS << '\n';
}

void ProWav::calculateLoudness(const juce::AudioBuffer<float>& audioBuffer, double sampleRate, bool stereo)
{
    const int numChannels{audioBuffer.getNumChannels()};
    const int numFrames{audioBuffer.getNumSamples()};
    std::unique_ptr<ebur128_state, Ebur128Deleter> state{
        ebur128_init(numChannels, static_cast<unsigned long>(sampleRate),
                     EBUR128_MODE_I | EBUR128_MODE_TRUE_PEAK)
    };
    if (!state)
    {
        throw std::runtime_error("Couldn't initialize LUFS analyzer");
    }

    std::vector<float> combinedVectors{};
    combinedVectors.reserve(static_cast<std::size_t>(numFrames) * numChannels);
    const float* leftSamples{audioBuffer.getReadPointer(0)};
    if (stereo)
    {
        const float* rightSamples{audioBuffer.getReadPointer(1)};
        for (int i{}; i < numFrames; ++i)
        {
            combinedVectors.push_back(leftSamples[i]);
            combinedVectors.push_back(rightSamples[i]);
        }
    }
    else
    {
        combinedVectors.assign(leftSamples, leftSamples + numFrames);
    }

    momentaryLoudness.clear();
    const auto windowFrames{static_cast<juce::int64>(std::llround(sampleRate * 0.4))};
    int processedFrames{};
    juce::int64 step{1};

    // Feed up to each 100 ms timestamp. Rounding absolute timestamps avoids
    // accumulating timing drift when the sample rate isn't divisible by 10.
    while (processedFrames < numFrames)
    {
        const auto nextTimestamp{static_cast<juce::int64>(std::llround(step * sampleRate / 10.0))};
        const int endFrame{static_cast<int>(std::min(
            static_cast<juce::int64>(numFrames),
            std::max(nextTimestamp, static_cast<juce::int64>(processedFrames) + 1)))};
        const int framesToAdd{endFrame - processedFrames};
        int result{ebur128_add_frames_float(
            state.get(),
            combinedVectors.data() + static_cast<std::size_t>(processedFrames) * numChannels,
            static_cast<std::size_t>(framesToAdd))};
        if (result != EBUR128_SUCCESS)
        {
            throw std::runtime_error("Couldn't process samples for loudness analysis");
        }
        processedFrames = endFrame;
        ++step;

        // Skip startup windows shorter than 400 ms. Include the final partial
        // step once a full window of audio is available.
        if (processedFrames >= windowFrames)
        {
            double loudness{};
            int status{ebur128_loudness_momentary(state.get(), &loudness)};
            if (status != EBUR128_SUCCESS)
            {
                throw std::runtime_error("Couldn't calculate momentary LUFS");
            }
            momentaryLoudness.push_back({processedFrames / sampleRate, loudness});
        }
    }

    double overallTruePeak{};
    for (int channel{}; channel < numChannels; ++channel)
    {
        double channelTruePeak{};
        int peakStatus{ebur128_true_peak(
            state.get(), static_cast<unsigned int>(channel), &channelTruePeak)};
        if (peakStatus != EBUR128_SUCCESS)
        {
            throw std::runtime_error("Couldn't calculate true peak");
        }
        if (channelTruePeak > overallTruePeak)
        {
            overallTruePeak = channelTruePeak;
        }
    }
    truePeakDbTP = overallTruePeak > 0.0
        ? 20.0 * std::log10(overallTruePeak)
        : -std::numeric_limits<double>::infinity();

    int status{ebur128_loudness_global(state.get(), &integratedLUFS)};
    if (status == EBUR128_SUCCESS)
    {
        std::cout << "Integrated loudness: " << integratedLUFS << " LUFS\n";
    }
    else
    {
        throw std::runtime_error("Couldn't calculate integrated LUFS");
    }
}

void ProWav::loadAudio(const juce::File& file)
{
    juce::AudioFormatManager formatManager{};
    formatManager.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader{formatManager.createReaderFor(file)};
    if (!reader)
    {
        throw std::runtime_error("Couldn't open audio file");
    }

    if (reader->numChannels != 1 && reader->numChannels != 2)
    {
        throw std::runtime_error("Audio must be mono or stereo");
    }
    const bool stereo{reader->numChannels == 2};
    if (reader->lengthInSamples <= 0 || reader->lengthInSamples > std::numeric_limits<int>::max())
    {
        throw std::runtime_error("Audio file is empty or too large for this buffer");
    }

    const int numChannels{static_cast<int>(reader->numChannels)};
    const int numSamples{static_cast<int>(reader->lengthInSamples)};
    juce::AudioBuffer<float> audioBuffer{numChannels, numSamples};
    if (!reader->read(&audioBuffer, 0, numSamples, 0, true, true))
    {
        throw std::runtime_error("Couldn't read audio samples");
    }
    if (!std::isfinite(reader->sampleRate) || reader->sampleRate <= 0.0)
        throw std::runtime_error("Invalid sample rate");

    calculatePeak(audioBuffer);
    calculateRMS(audioBuffer, stereo);
    calculateLoudness(audioBuffer, reader->sampleRate, stereo);

    durationSeconds = numSamples / reader->sampleRate;
    sourceFile = file;
    sampleRate = reader->sampleRate;
    channels = numChannels;
    analyzed = true;

    std::cout << "Raw peak: " << overallPeak << '\n';
    std::cout << "Peak dBFS: " << peakDbFS << '\n';
    std::cout << "RMS dBFS: " << rmsDbFS << '\n';
    std::cout << "Channels: " << numChannels << '\n';
}
