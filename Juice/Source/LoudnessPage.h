//
// Created by Cade McBeth on 2026-11-11.
//

#pragma once
#include <JuceHeader.h>

class LoudnessPage : public juce::Component
{
public:
    LoudnessPage();

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    juce::Label title;
};