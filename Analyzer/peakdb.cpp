#include <iostream>
#include <JuceHeader.h>
// includes the libebur128 library for our LUFS analyzer.
#include <ebur128.h>


class Analyzer
{
    
};

int main()
{
    // Create the wav file to be tested.
    juce::File wavFile { "C:/CSC475Project/StemHandler/outputs/Boulder Going/other.wav" };

    // Set up the format manager and register WAV
    juce::AudioFormatManager formatManager;
    // registers basic formats like wav
    formatManager.registerBasicFormats();

    // Create a reader for the file
    std::unique_ptr<juce::AudioFormatReader> reader(formatManager.createReaderFor(wavFile));

    if (reader)
    {
        auto numChannels = static_cast<int>(reader->numChannels);
        auto numSamples = static_cast<int>(reader->lengthInSamples);

        // Allocate a buffer to hold the samples
        juce::AudioBuffer<float> audioBuffer(numChannels, numSamples);

        // Read all samples from the file into the buffer
        reader->read(&audioBuffer, 0, numSamples, 0, true, true);

        // Access the amplitude samples for channel 0 (left)
        // const float *leftChannelSamples = audioBuffer.getReadPointer(0);
        // const float *rightChannelSamples = audioBuffer.getReadPointer(1);

        float overallPeak = audioBuffer.getMagnitude(0, audioBuffer.getNumSamples());

        float peakAmp = juce::Decibels::gainToDecibels(overallPeak);

        float leftRMS {audioBuffer.getRMSLevel(0, 0, numSamples)};
        float rightRMS{audioBuffer.getRMSLevel(1, 0, numSamples)};
        float overallRMS{std::sqrt(leftRMS * leftRMS + rightRMS * rightRMS) / 2.0f};
        float overallRMSdB{juce::Decibels::gainToDecibels(overallRMS)};

     
        std::unique_ptr<ebur128_state> state{ebur128_init(numChannels, static_cast<unsigned long>(reader->sampleRate), EBUR128_MODE_I)};
             

        if (!state)
        {
            std::cerr << "Couldn't initialize LUFS analyzer";
        }
        std::vector<float> combinedVectors{};
        const float *leftSamples{audioBuffer.getReadPointer(0)};
        const float *rightSamples{audioBuffer.getReadPointer(1)};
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
        double integratedLUFS{};

        int status{ebur128_loudness_global(
            state.get(),
            &integratedLUFS)
        };

        if (status = EBUR128_SUCCESS)
        {
            std::cout << "Integrated loudness: "
            << integratedLUFS << " LUFS\n";
        }
        

        std::cout << "Raw peak: " << overallPeak << '\n';
        std::cout << "Peak dBFS: " << peakAmp << '\n';
        std::cout << "Channels: " << numChannels << '\n';
        std::cout << "LeftChannelRMS: " << leftRMS << '\n';
        std::cout << "RightChannelRMS: " << rightRMS << '\n';

    }
}
