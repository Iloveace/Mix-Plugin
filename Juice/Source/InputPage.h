//
// Created by Cade McBeth on 2026-11-11.
//

#pragma once
#include <JuceHeader.h>
#include "WaveformView.h"

class InputPage : public juce::Component, private juce::Timer
{
public:
    explicit InputPage (JuiceAudioProcessor& p);

    void paint (juce::Graphics& g) override;
    void resized() override;

    juce::TextButton& getSourceRecordButton() { return sourceRecordButton; }

private:
    void chooseReferenceFile();
    void timerCallback() override;      // keeps the Play button in sync with the processor

    JuiceAudioProcessor& processor;

    juce::Label title;

    // Source audio: what we record from the DAW
    juce::Label sourceHeading;
    juce::TextButton sourceRecordButton { "Record" };
    WaveformView sourceWaveform;

    // Reference audio: a file loaded from disk
    juce::Label referenceHeading;
    juce::TextButton referenceLoadButton { "Load Reference..." };
    juce::TextButton referencePlayButton { "Play" };
    juce::TextButton referenceLoopButton { "Loop" };
    WaveformView referenceWaveform;
    std::unique_ptr<juce::FileChooser> fileChooser;   // must outlive the open dialog

    // stem separation
    juce::ToggleButton stemToggle { "Analyze reference" };
    juce::Label analysisHint{};
};
