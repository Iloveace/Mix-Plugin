//
// Created by Cade McBeth on 2026-11-11.
//
#include "InputPage.h"

InputPage::InputPage()
{
    // title config
    title.setText ("Input", juce::dontSendNotification);
    title.setFont (juce::FontOptions (24.0f));
    addAndMakeVisible (title);

    // source and ref audio config
    sourceHeading.setText("Source Audio", juce::dontSendNotification);
    title.setFont (juce::FontOptions (20.0f));
    addAndMakeVisible (sourceHeading);

    sourceFileName.setText("No File", juce::dontSendNotification);
    addAndMakeVisible (sourceFileName);

    addAndMakeVisible (sourceLoadButton);
    addAndMakeVisible (sourceRecordButton);

    // recording button config - AG
    sourceRecordButton.setClickingTogglesState (true);

    // stem separation config
    stemSelector.addItemList ({ "Drums", "Bass", "Vocals", "Guitar", "Piano", "Other" }, 1);
    stemSelector.setSelectedId (1, juce::dontSendNotification);
    stemSelector.setEnabled (false);   // greyed out until the toggle is on

    stemToggle.onClick = [this]
    {
        stemSelector.setEnabled (stemToggle.getToggleState());
    };

    addAndMakeVisible (stemToggle);
    addAndMakeVisible (stemSelector);

}

void InputPage::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff2b2b2b));
}

void InputPage::resized()
{
    auto area = getLocalBounds().reduced (16);
    title.setBounds (area.removeFromTop (36));
    area.removeFromTop(16);

    sourceHeading.setBounds (area.removeFromTop (30));
    area.removeFromTop (8);

    auto buttonRow = area.removeFromTop (36);
    sourceLoadButton.setBounds (buttonRow.removeFromLeft (120));
    buttonRow.removeFromLeft (10);                 // gap between buttons
    sourceRecordButton.setBounds (buttonRow.removeFromLeft (120));

    area.removeFromTop (8);
    sourceFileName.setBounds (area.removeFromTop (24));

    area.removeFromTop (10);
    auto stemRow = area.removeFromTop (36);
    stemToggle.setBounds (stemRow.removeFromLeft (120));
    buttonRow.removeFromLeft (10);                 // gap between buttons
    stemSelector.setBounds (stemRow.removeFromLeft (120));
}