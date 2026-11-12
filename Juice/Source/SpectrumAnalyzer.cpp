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
std::vector<float> SpectrumAnalyzer::analyze (const juce::AudioBuffer<float>& audio)
{
    std::vector<float> average (numBins, 0.0f);

    const int numSamples  = audio.getNumSamples();
    const int numChannels = audio.getNumChannels();

    if (numSamples < fftSize || numChannels == 0)
    {
        return average;
    }
    const int hop = fftSize / 2;
    int numFrames = 0;
    return average;

}

float SpectrumAnalyzer::binToFrequency (int bin,  double sampleRate)
{
    return (double) (bin * sampleRate / fftSize);
}