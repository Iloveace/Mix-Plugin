//
// Created by Cade McBeth on 2026-11-11.
//

#ifndef JUICE_INPUTPAGE_H
#define JUICE_INPUTPAGE_H

#endif //JUICE_INPUTPAGE_H
#pragma once
#include <JuceHeader.h>

class InputPage : public juce::Component
{
public:
    InputPage();

    void paint (juce::Graphics& g) override;
    void resized() override;

    TextButton& getSourceRecordButton() {
        return sourceRecordButton;
    }

private:
    juce::Label title;

    juce::Label sourceHeading;
    juce::TextButton sourceLoadButton { "Load Reference"};
    juce::TextButton sourceRecordButton { "Record" };
    juce::Label sourceFileName;

    // stem separation
    juce::ToggleButton stemToggle { "Stem separation" };
    juce::ComboBox stemSelector;
};