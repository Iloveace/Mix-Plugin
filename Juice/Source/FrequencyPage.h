//
// Created by Cade McBeth on 2026-11-11.
//

#pragma once
#include <JuceHeader.h>
#include "FrequencyBands.h"
#include "TrackAnalysis.h"

class JuiceAudioProcessor;

class FrequencyPage : public juce::Component, private juce::Timer
{
public:
    explicit FrequencyPage (JuiceAudioProcessor& p);
    ~FrequencyPage() override;

    void paint (juce::Graphics& g) override;
    void resized() override;

    void runAnalysis(bool preserveRecording = false);

private:
    void timerCallback() override;
    void invalidateAnalysis(bool preserveRecording = false);
    struct Result
    {
        int generation{};
        std::vector<float> reference, mix;
        double sampleRate{};
        juce::String error;
    };
    void drawSpectrumPlot (juce::Graphics& g, juce::Rectangle<int> bounds);
    void drawBandComparison (juce::Graphics& g, juce::Rectangle<int> bounds);

    JuiceAudioProcessor& processor;

    juce::Label title;
    juce::TextButton analyzeButton { "Analyze" };
    juce::ComboBox stemSelector, comparisonSelector;

    std::vector<float> userSpec;
    std::vector<float> refSpec;
    std::vector<BandResult> bandResults;
    juce::String currentStem { "Other" };
    double analyzedSampleRate = 44100.0;

    bool hasAnalysis = false;
    juce::String statusMessage { "Load a reference track and record audio, then click Analyze." };

    juce::Rectangle<int> plotBounds;
    juce::Rectangle<int> bandsBounds;

    int referenceRevision{-1}, mixRevision{-1}, inputRevision{-1};
    bool pending{};
    std::atomic<int> generation{};
    juce::CriticalSection resultLock;
    std::optional<Result> completed;
    juce::ThreadPool analysisPool{1};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FrequencyPage)
};
