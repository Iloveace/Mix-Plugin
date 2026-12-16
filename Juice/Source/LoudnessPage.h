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
    void chooseMix();
    void drawHistory(juce::Graphics& g, const ProWav* audio, juce::Colour colour);

    JuiceAudioProcessor& processor;
    juce::TextButton analyzeButton{"Analyze"};
    juce::TextButton cancelButton{"Cancel analysis"};
    juce::TextButton loadMixButton{"Load user mix..."};
    juce::ComboBox comparisonSelector{};
    std::unique_ptr<juce::FileChooser> chooser;
    juce::ComboBox stemSelector{};
    juce::ComboBox anchorSelector{};
    juce::Label stemLabel{}, anchorLabel{}, timeLabel{};
    juce::Slider historyTime{};
    juce::TextEditor report{};
    juce::Rectangle<int> historyBounds{};
    TrackAnalysis::Snapshot reference{};
    TrackAnalysis::Snapshot mix{};
    JuiceAudioProcessor::RecordingAnalysis recording{};
    int referenceRevision{-1}, recordingRevision{-1};
    int mixRevision{-1};
    JuiceAudioProcessor::ReferenceTrack::Status inputStatus{
        JuiceAudioProcessor::ReferenceTrack::Status::empty};
    bool dirty{true};
};
