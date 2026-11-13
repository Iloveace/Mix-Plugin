/*
  ==============================================================================

    This file contains the basic framework code for a JUCE plugin editor.

  ==============================================================================
*/

#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "InputPage.h"


namespace juce {
    class AudioProcessorEditor;
}

//==============================================================================
JuiceAudioProcessorEditor::JuiceAudioProcessorEditor (JuiceAudioProcessor& p) : juce::AudioProcessorEditor (&p),
#if JucePlugin_Enable_ARA
    AudioProcessorEditorARAExtension (&p),
#endif
    audioProcessor (p),

    // Redundant, but good to see what members are being used in rendering of tabs below.
    inputPage(),
    loudnessPage(),
    dynamicsPage(),
    frequencyPage(),

    // TODO: Add attachments to this init list.
    recordButtonAttachment(audioProcessor.getState(), "record", inputPage.getSourceRecordButton())
{
   #if JucePlugin_Enable_ARA
    // ARA plugins must be resizable for proper view embedding
    setResizable (true, false);
   #endif

    // Make sure that before the constructor has finished, you've set the
    // editor's size to whatever you need it to be.
    tabs.addTab ("Input", juce::Colour (0xff2b2b2b), &inputPage, false);
    tabs.addTab ("Loudness", juce::Colour (0xff2b2b2b), &loudnessPage, false);
    tabs.addTab ("Frequency", juce::Colour (0xff2b2b2b), &frequencyPage, false);
    tabs.addTab ("Dynamics", juce::Colour (0xff2b2b2b), &dynamicsPage, false);
    addAndMakeVisible(tabs);
    setSize (400, 300);
}

JuiceAudioProcessorEditor::~JuiceAudioProcessorEditor()
{
}

//==============================================================================
void JuiceAudioProcessorEditor::paint (juce::Graphics& g)
{
    // (Our component is opaque, so we must completely fill the background with a solid colour)
    g.fillAll (getLookAndFeel().findColour (juce::ResizableWindow::backgroundColourId));

    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (15.0f));
}

void JuiceAudioProcessorEditor::resized()
{
    // This is generally where you'll want to lay out the positions of any
    // subcomponents in your editor..
    tabs.setBounds (getLocalBounds());
}
