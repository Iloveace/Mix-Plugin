//
// Created by Cade McBeth on 2026-11-11.
//
#include "LoudnessPage.h"

LoudnessPage::LoudnessPage()
{
    title.setText ("Loudness", juce::dontSendNotification);
    title.setFont (juce::FontOptions (24.0f));
    addAndMakeVisible (title);
}

void LoudnessPage::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff2b2b2b));
}

void LoudnessPage::resized()
{
    auto area = getLocalBounds().reduced (16);
    title.setBounds (area.removeFromTop (36));
}