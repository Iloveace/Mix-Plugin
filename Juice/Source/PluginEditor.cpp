/*
  ==============================================================================

    This file contains the basic framework code for a JUCE plugin editor.

  ==============================================================================
*/

#include "PluginProcessor.h"
#include "PluginEditor.h"


namespace juce {
    class AudioProcessorEditor;
}

//==============================================================================
JuiceAudioProcessorEditor::JuiceAudioProcessorEditor (JuiceAudioProcessor& p)
    : juce::AudioProcessorEditor (&p),
#if JucePlugin_Enable_ARA
      AudioProcessorEditorARAExtension (&p),
#endif
      audioProcessor (p)
{
   #if JucePlugin_Enable_ARA
    // ARA plugins must be resizable for proper view embedding
    setResizable (true, false);
   #endif

    // Make sure that before the constructor has finished, you've set the
    // editor's size to whatever you need it to be.
    tabs.addTab ("Input", juce::Colour (0xff2b2b2b), new InputPage(), true);
    tabs.addTab ("Loudness", juce::Colour (0xff2b2b2b), new LoudnessPage(), true);
    tabs.addTab ("Frequency", juce::Colour (0xff2b2b2b), new FrequencyPage(), true);
    tabs.addTab ("Dynamics", juce::Colour (0xff2b2b2b), new DynamicsPage(), true);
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
