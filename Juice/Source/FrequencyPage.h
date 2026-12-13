//
// Created by Cade McBeth on 2026-11-11.
//

#pragma once
#include <JuceHeader.h>

class FrequencyPage : public juce::Component
{
public:
    FrequencyPage();

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    juce::Label title;
};