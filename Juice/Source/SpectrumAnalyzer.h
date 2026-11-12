//
// Created by Cade McBeth on 2026-11-11.
//

#ifndef JUICE_SPECTRUMANALYZER_H
#define JUICE_SPECTRUMANALYZER_H

#endif //JUICE_SPECTRUMANALYZER_H
#pragma once
#include <JuceHeader.h>

class SpectrumAnalyzer
{
public:
    static constexpr int fftOrder = 12;
    static constexpr int fftSize = 1 << fftOrder;
    static constexpr int numBins = fftSize / 2;

    SpectrumAnalyzer();

    // returns long-term average magnitude in dB
    std::vector<float> analyze (const juce::AudioBuffer<float>& audio);
    static float binToFrequency (int bin,  double sampleRate);

private:
    juce::dsp::FFT fft;
    juce::dsp::WindowingFunction<float> window;
};