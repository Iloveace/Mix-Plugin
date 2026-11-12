//
// Created by Cade McBeth on 2026-11-11.
//

#ifndef JUICE_DYNAMICSPAGE_H
#define JUICE_DYNAMICSPAGE_H

#endif //JUICE_DYNAMICSPAGE_H
#pragma once
#include <JuceHeader.h>

class DynamicsPage : public juce::Component
{
public:
    DynamicsPage();

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    juce::Label title;
};