//
// Created by Cade McBeth on 2026-11-11.
//

#pragma once
#include <JuceHeader.h>
#include "FrequencyBands.h"

class JuiceAudioProcessor;

class FrequencyPage : public juce::Component
{
public:
    explicit FrequencyPage (JuiceAudioProcessor& p);

    void paint (juce::Graphics& g) override;
    void resized() override;

    void runAnalysis();

private:
    void drawSpectrumPlot (juce::Graphics& g, juce::Rectangle<int> bounds);
    void drawBandComparison (juce::Graphics& g, juce::Rectangle<int> bounds);

    JuiceAudioProcessor& processor;

    juce::Label title;
    juce::ComboBox stemSelector;
    juce::TextButton analyzeButton { "Analyze" };

    std::vector<float> userSpec;
    std::vector<float> refSpec;
    std::vector<BandResult> bandResults;
    juce::String currentStem { "Other" };
    double analyzedSampleRate = 44100.0;

    bool hasAnalysis = false;
    juce::String statusMessage { "Load a reference track and record audio, then click Analyze." };

    juce::Rectangle<int> plotBounds;
    juce::Rectangle<int> bandsBounds;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FrequencyPage)
};