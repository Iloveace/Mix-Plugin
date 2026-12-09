//
// Created by Cade McBeth on 2026-11-11.
//

#pragma once
#include <JuceHeader.h>
#include "WaveformView.h"

class InputPage : public juce::Component
{
public:
    explicit InputPage (JuiceAudioProcessor& p);

    void paint (juce::Graphics& g) override;
    void resized() override;

    juce::TextButton& getSourceRecordButton() { return sourceRecordButton; }

private:
    juce::Label title;

    juce::Label sourceHeading;
    juce::TextButton sourceLoadButton { "Load Reference"};
    juce::TextButton sourceRecordButton { "Record" };
    juce::Label sourceFileName;

    // stem separation
    juce::ToggleButton stemToggle { "Stem separation" };
    juce::ComboBox stemSelector;

    // shows what has been recorded so far
    WaveformView waveform;
};