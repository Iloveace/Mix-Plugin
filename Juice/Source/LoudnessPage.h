//
// Created by Cade McBeth on 2026-11-11.
//

#ifndef JUICE_LOUDNESSPAGE_H
#define JUICE_LOUDNESSPAGE_H

#endif //JUICE_LOUDNESSPAGE_H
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