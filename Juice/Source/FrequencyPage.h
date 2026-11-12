//
// Created by Cade McBeth on 2026-11-11.
//

#ifndef JUICE_FREQUENCYPAGE_H
#define JUICE_FREQUENCYPAGE_H

#endif //JUICE_FREQUENCYPAGE_H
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