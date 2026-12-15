//
// Created by Cade McBeth on 2026-11-11.
//
#include "InputPage.h"

InputPage::InputPage (JuiceAudioProcessor& p)
    : processor (p),
      sourceWaveform    (makeRecordingProvider (p), juce::Colours::orange,      "No recording yet"),
      referenceWaveform (makeReferenceProvider (p), juce::Colours::lightskyblue, "No reference loaded")
{
    // title config
    title.setText ("Input", juce::dontSendNotification);
    title.setFont (juce::FontOptions (24.0f));
    addAndMakeVisible (title);

    // source audio (recorded from the DAW)
    sourceHeading.setText ("Source Audio", juce::dontSendNotification);
    sourceHeading.setFont (juce::FontOptions (20.0f));
    addAndMakeVisible (sourceHeading);

    // recording button config - AG
    sourceRecordButton.setClickingTogglesState (true);
    addAndMakeVisible (sourceRecordButton);
    addAndMakeVisible (sourceWaveform);

    // reference audio (loaded from a file)
    referenceHeading.setText ("Reference Audio", juce::dontSendNotification);
    referenceHeading.setFont (juce::FontOptions (20.0f));
    addAndMakeVisible (referenceHeading);

    referenceLoadButton.onClick = [this] { chooseReferenceFile(); };
    addAndMakeVisible (referenceLoadButton);
    addAndMakeVisible (referenceWaveform);

    referencePlayButton.onClick = [this]
    {
        if (processor.isReferencePlaying())
            processor.stopReferencePlayback();
        else
            processor.startReferencePlayback();

        timerCallback();                // update the button text straight away
    };
    addAndMakeVisible (referencePlayButton);
    startTimerHz (10);                  // check 10 times a second whether playback ended by itself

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

void InputPage::chooseReferenceFile()
{
    fileChooser = std::make_unique<juce::FileChooser> ("Choose a reference track...",
                                                       juce::File::getSpecialLocation (juce::File::userMusicDirectory),
                                                       processor.getReferenceFileWildcard());

    // Async: the dialog doesn't block the plugin. The callback runs later on the message thread.
    fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& chooser)
                              {
                                  const auto file = chooser.getResult();

                                  if (file.existsAsFile())
                                      processor.loadAudioFile (file);
                              });
}

void InputPage::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff2b2b2b));
}

void InputPage::resized()
{
    auto area = getLocalBounds().reduced (16);
    title.setBounds (area.removeFromTop (36));
    area.removeFromTop (12);

    // stem separation row sits along the bottom
    auto stemRow = area.removeFromBottom (36);
    area.removeFromBottom (12);
    stemToggle.setBounds (stemRow.removeFromLeft (150));
    stemRow.removeFromLeft (10);                   // gap between controls
    stemSelector.setBounds (stemRow.removeFromLeft (120));

    // two columns: source on the left, reference on the right
    const int columnWidth = (area.getWidth() - 16) / 2;
    auto left = area.removeFromLeft (columnWidth);
    area.removeFromLeft (16);
    auto right = area;

    sourceHeading.setBounds (left.removeFromTop (30));
    left.removeFromTop (8);
    sourceRecordButton.setBounds (left.removeFromTop (36).removeFromLeft (120));
    left.removeFromTop (8);
    sourceWaveform.setBounds (left);

    referenceHeading.setBounds (right.removeFromTop (30));
    right.removeFromTop (8);
    auto referenceButtons = right.removeFromTop (36);
    referenceLoadButton.setBounds (referenceButtons.removeFromLeft (150));
    referenceButtons.removeFromLeft (8);
    referencePlayButton.setBounds (referenceButtons.removeFromLeft (80));
    right.removeFromTop (8);
    referenceWaveform.setBounds (right);
}


// Message thread, 10 times a second: the playback can end on its own (end of file),
// so the button asks the processor what's going on rather than remembering it itself.
void InputPage::timerCallback()
{
    const bool playing  = processor.isReferencePlaying();
    const bool hasAudio = processor.getReferenceTrack().status == JuiceAudioProcessor::ReferenceTrack::Status::ready;

    referencePlayButton.setButtonText (playing ? "Stop" : "Play");
    referencePlayButton.setEnabled (playing || hasAudio);
}
