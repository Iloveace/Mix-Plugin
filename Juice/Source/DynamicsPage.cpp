//
// Created by Cade McBeth on 2026-11-11.
//
#include "DynamicsPage.h"

DynamicsPage::DynamicsPage()
{
    title.setText ("Dynamics", juce::dontSendNotification);
    title.setFont (juce::FontOptions (24.0f));
    addAndMakeVisible (title);
}

void DynamicsPage::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff2b2b2b));
}

void DynamicsPage::resized()
{
    auto area = getLocalBounds().reduced (16);
    title.setBounds (area.removeFromTop (36));
}