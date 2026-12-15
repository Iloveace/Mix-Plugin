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

    referenceLoopButton.setClickingTogglesState (true);      // stays lit while on, like Record
    referenceLoopButton.setToggleState (processor.isReferenceLooping(), juce::dontSendNotification);
    referenceLoopButton.onClick = [this]
    {
        processor.setReferenceLooping (referenceLoopButton.getToggleState());
    };
    addAndMakeVisible (referenceLoopButton);
    startTimerHz (10);                  // check 10 times a second whether playback ended by itself

    // stem separation config
    analysisHint.setText("Results on the Loudness tab", juce::dontSendNotification);

    stemToggle.onClick = [this]
    {
        if (stemToggle.getToggleState())
            processor.analyzeReference();
        else
            processor.getTrackAnalysis().cancel(TrackAnalysis::Source::reference);
    };

    addAndMakeVisible (stemToggle);
    addAndMakeVisible (analysisHint);
    stemToggle.setEnabled(false);
}

void InputPage::timerCallback()
{
    // Analysis toggle (Cade)
    const auto analysis{processor.getTrackAnalysis().get(TrackAnalysis::Source::reference)};
    const bool running{analysis.status == TrackAnalysis::Status::running};
    const bool hasAudio{processor.getReferenceTrack().status
        == JuiceAudioProcessor::ReferenceTrack::Status::ready};

    stemToggle.setEnabled(running || hasAudio);
    stemToggle.setToggleState(running, juce::dontSendNotification);
    stemToggle.setButtonText(running ? "Cancel analysis" : "Analyze reference");
    analysisHint.setText(analysis.status == TrackAnalysis::Status::failed
        ? "Analysis failed - see Loudness tab" : "Results on the Loudness tab",
        juce::dontSendNotification);

    // Play button: playback can end on its own (end of file), so ask the processor
    const bool playing{processor.isReferencePlaying()};
    referencePlayButton.setButtonText(playing ? "Stop" : "Play");
    referencePlayButton.setEnabled(playing || hasAudio);
}

void InputPage::chooseReferenceFile()
{
    fileChooser = std::make_unique<juce::FileChooser> ("Choose a reference track...",
                                                       juce::File::getSpecialLocation (juce::File::userMusicDirectory),
                                                       processor.getReferenceFileWildcard());

    // Async: the dialog doesn't block the plugin. The callback runs later on the message thread.
    juce::Component::SafePointer<InputPage> safe{this};
    fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [safe] (const juce::FileChooser& chooser)
                              {
                                  const auto file = chooser.getResult();

                                  if (safe && file.existsAsFile())
                                      safe->processor.loadAudioFile (file);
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
    analysisHint.setBounds(stemRow);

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
    referenceButtons.removeFromLeft (8);
    referenceLoopButton.setBounds (referenceButtons.removeFromLeft (60));
    right.removeFromTop (8);
    referenceWaveform.setBounds (right);
}

