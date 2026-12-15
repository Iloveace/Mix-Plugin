//
// Created by Cade McBeth on 2026-11-11.
// Dynamics comparison: Austin Goertz.
//
// Compares the dynamics of the recording (as it is, no stem separation) with the selected
// stem of the reference. Same polling pattern as LoudnessPage: a Timer checks the revision
// numbers of both analyses and redraws when something changed.
//
#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "DynamicsMetrics.h"

class DynamicsPage : public juce::Component, private juce::Timer
{
public:
    explicit DynamicsPage (JuiceAudioProcessor& p);
    ~DynamicsPage() override;

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    enum GraphType { shortTermGraph = 1, psrGraph = 2 };   // ComboBox item ids

    void timerCallback() override;
    void refresh();                      // rebuilds the text report
    Track::Stem getSelectedStem() const;
    const ProWav* getReferenceStem() const;
    const ProWav* getRecording() const;
    void drawGraph (juce::Graphics& g) const;

    JuiceAudioProcessor& processor;

    juce::TextButton analyzeButton { "Analyze" };
    juce::Label stemLabel, graphLabel;
    juce::ComboBox stemSelector, graphSelector;
    juce::TextEditor report;
    juce::Rectangle<int> graphBounds;

    // Latest analysis results (immutable once published, safe to keep and read)
    TrackAnalysis::Snapshot reference{};
    JuiceAudioProcessor::RecordingAnalysis recording{};
    int referenceRevision { -1 }, recordingRevision { -1 };
    bool dirty { true };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DynamicsPage)
};
