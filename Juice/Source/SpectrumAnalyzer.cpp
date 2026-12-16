//
// Created by Cade McBeth on 2026-11-11.
//
#include "SpectrumAnalyzer.h"
SpectrumAnalyzer::SpectrumAnalyzer ()
    : fft (fftOrder),
      window (fftSize, juce::dsp::WindowingFunction<float>::hann)
{
}

// spectrum analysis function: takes audio from given buffer and returns array of dB vals for different
// spectrum ranges
std::vector<float> SpectrumAnalyzer::analyze (const juce::AudioBuffer<float>& audio,
                                           const std::function<bool()>& cancelled)
{
    std::vector<float> average (numBins, 0.0f);

    const int numSamples  = audio.getNumSamples();
    const int numChannels = audio.getNumChannels();

    // safety check that ensures given audio is long enough
    if (numSamples < fftSize || numChannels == 0)
    {
        return average;
    }

    const int hop = fftSize / 2;
    float numFrames = 0;
    for (int start = 0; start + fftSize <= numSamples; start += hop)
    {
        if (cancelled && cancelled()) return {};
        // Include both channels without cancelling out-of-phase stereo audio.
        for (int channel{}; channel < numChannels; ++channel)
        {
            // Twice the size due to JUCE FFT requirements.
            std::vector<float> fftData (2 * fftSize, 0.0f);
            for (int i = 0; i < fftSize; i++)
                fftData[i] = audio.getSample (channel, start + i);

            window.multiplyWithWindowingTable (fftData.data(), fftSize);
            fft.performFrequencyOnlyForwardTransform (fftData.data());
            for (int bin = 0; bin < numBins; ++bin)
                average[bin] += fftData[bin];
            ++numFrames;
        }
    }

    // final loop takes the total magnitudes, averages them per bin, then converts them to dB for analysis
    for (int bin = 0; bin < numBins; ++bin)
    {
        float averageMagnitude = (average[bin] / numFrames) / (fftSize * 0.25f);   // sum -> normalized average
        average[bin] = juce::Decibels::gainToDecibels (averageMagnitude);
    }

    return average;
}

float SpectrumAnalyzer::binToFrequency (int bin,  double sampleRate)
{
    return (double) (bin * sampleRate / fftSize);
}
