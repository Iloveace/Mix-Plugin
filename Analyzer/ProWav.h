#pragma once

#include <iostream>
#include <JuceHeader.h>
#include <ebur128.h>
#include <cmath>
#include <limits>
#include <memory>
#include <stdexcept>
#include <vector>

class ProWav
{
public:
    explicit ProWav(const juce::File& file)
    {
        loadAudio(file);
    }

    double getPeakDbFS() const { return peakDbFS; }
    double getRmsDbFS() const { return rmsDbFS; }
    double getMeanSquarePower() const { return meanSquarePower; }
    double getIntegratedLUFS() const { return integratedLUFS; }

private:
    float overallPeak{};
    double peakDbFS{};
    double rmsDbFS{};
    double meanSquarePower{};
    double integratedLUFS{};

    // unique_ptr calls this automatically when the LUFS state leaves scope.
    struct Ebur128Deleter
    {
        void operator()(ebur128_state* state) const
        {
            ebur128_destroy(&state);
        }
    };

    void calculatePeak(const juce::AudioBuffer<float>& audioBuffer)
    {
        overallPeak = audioBuffer.getMagnitude(0, audioBuffer.getNumSamples());
        peakDbFS = juce::Decibels::gainToDecibels(overallPeak);
    }

    void calculateRMS(const juce::AudioBuffer<float>& audioBuffer)
    {
        const int numSamples{audioBuffer.getNumSamples()};
        float leftRMS{audioBuffer.getRMSLevel(0, 0, numSamples)};
        float rightRMS{audioBuffer.getRMSLevel(1, 0, numSamples)};

        // Average the channel powers before taking the square root.
        meanSquarePower = (leftRMS * leftRMS + rightRMS * rightRMS) / 2.0f;
        double overallRMS{std::sqrt(meanSquarePower)};
        rmsDbFS = juce::Decibels::gainToDecibels(overallRMS);

        std::cout << "LeftChannelRMS: " << leftRMS << '\n';
        std::cout << "RightChannelRMS: " << rightRMS << '\n';
    }

    void calculateIntegratedLUFS(const juce::AudioBuffer<float>& audioBuffer, double sampleRate)
    {
        const int numChannels{audioBuffer.getNumChannels()};
        std::unique_ptr<ebur128_state, Ebur128Deleter> state{
            ebur128_init(numChannels, static_cast<unsigned long>(sampleRate), EBUR128_MODE_I)
        };

        if (!state)
        {
            throw std::runtime_error("Couldn't initialize LUFS analyzer");
        }

        std::vector<float> combinedVectors{};
        const float* leftSamples{audioBuffer.getReadPointer(0)};
        const float* rightSamples{audioBuffer.getReadPointer(1)};
        for (int i{}; i < audioBuffer.getNumSamples(); ++i)
        {
            combinedVectors.push_back(leftSamples[i]);
            combinedVectors.push_back(rightSamples[i]);
        }

        int result{ebur128_add_frames_float(
            state.get(),
            combinedVectors.data(),
            static_cast<std::size_t>(audioBuffer.getNumSamples()))
        };
        if (result != EBUR128_SUCCESS)
        {
            throw std::runtime_error("Couldn't process samples for LUFS analysis");
        }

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

    void loadAudio(const juce::File& file)
    {
        juce::AudioFormatManager formatManager{};
        formatManager.registerBasicFormats();

        std::unique_ptr<juce::AudioFormatReader> reader{formatManager.createReaderFor(file)};
        if (!reader)
        {
            throw std::runtime_error("Couldn't open audio file");
        }

        // The prototype's RMS and interleaving code uses left and right channels.
        if (reader->numChannels != 2)
        {
            throw std::runtime_error("This prototype requires a stereo audio file");
        }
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

        calculatePeak(audioBuffer);
        calculateRMS(audioBuffer);
        calculateIntegratedLUFS(audioBuffer, reader->sampleRate);

        std::cout << "Raw peak: " << overallPeak << '\n';
        std::cout << "Peak dBFS: " << peakDbFS << '\n';
        std::cout << "RMS dBFS: " << rmsDbFS << '\n';
        std::cout << "Channels: " << numChannels << '\n';
    }
};
