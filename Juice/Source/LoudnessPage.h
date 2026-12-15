#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"

class LoudnessPage : public juce::Component, private juce::Timer
{
public:
    explicit LoudnessPage(JuiceAudioProcessor& processor);
    ~LoudnessPage() override;
    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    void timerCallback() override;
    void refresh();
    void drawHistory(juce::Graphics& g, const ProWav* audio, juce::Colour colour);

    JuiceAudioProcessor& processor;
    juce::TextButton analyzeButton{"Analyze"};
    juce::TextButton cancelButton{"Cancel analysis"};
    juce::ComboBox stemSelector{};
    juce::ComboBox anchorSelector{};
    juce::Label stemLabel{}, anchorLabel{}, timeLabel{};
    juce::Slider historyTime{};
    juce::TextEditor report{};
    juce::Rectangle<int> historyBounds{};
    TrackAnalysis::Snapshot reference{};
    JuiceAudioProcessor::RecordingAnalysis recording{};
    int referenceRevision{-1}, recordingRevision{-1};
    JuiceAudioProcessor::ReferenceTrack::Status inputStatus{
        JuiceAudioProcessor::ReferenceTrack::Status::empty};
    bool dirty{true};
};
