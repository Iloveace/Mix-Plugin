/*
  ==============================================================================

    This file contains the basic framework code for a JUCE plugin editor.

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "InputPage.h"
#include "LoudnessPage.h"
#include "FrequencyPage.h"
#include "DynamicsPage.h"
//==============================================================================
/**
*/
class JuiceAudioProcessorEditor  : public juce::AudioProcessorEditor
                            #if JucePlugin_Enable_ARA
                             , public juce::AudioProcessorEditorARAExtension
                            #endif
{
public:
    JuiceAudioProcessorEditor (JuiceAudioProcessor&);
    ~JuiceAudioProcessorEditor() override;

    //==============================================================================
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    // This reference is provided as a quick way for your editor to
    // access the processor object that created it.
    JuiceAudioProcessor& audioProcessor;

    // Bring in the UI classes
    InputPage inputPage;
    LoudnessPage loudnessPage;
    FrequencyPage frequencyPage;
    DynamicsPage dynamicsPage;

    TabbedComponent tabs { juce::TabbedButtonBar::TabsAtTop };

    // TODO: Add Attachment instances to link UI components to processor variables for every button
    AudioProcessorValueTreeState::ButtonAttachment recordButtonAttachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (JuiceAudioProcessorEditor)
};
