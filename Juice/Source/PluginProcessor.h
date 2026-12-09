/*
  ==============================================================================

    This file contains the basic framework code for a JUCE plugin processor.

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>

#include "juce_core/system/juce_PlatformDefs.h"

//==============================================================================
/**
*/
class JuiceAudioProcessor  : public juce::AudioProcessor
                            #if JucePlugin_Enable_ARA
                             , public juce::AudioProcessorARAExtension
                            #endif
                             , private juce::AsyncUpdater
{
public:
    //==============================================================================
    JuiceAudioProcessor();
    ~JuiceAudioProcessor() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

   #ifndef JucePlugin_PreferredChannelConfigurations
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
   #endif

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    //==============================================================================
    const juce::String getName() const override;

    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;

    //==============================================================================
    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int index, const juce::String& newName) override;

    //==============================================================================
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getState() { return state; }

    //==============================================================================
    // Safe to call from the message thread (UI / Timer).
    // Number of valid recorded samples per channel. Only meaningful to read the
    // audio itself while recording is OFF.
    int getRecordedLength() const noexcept            { return recordedLength.load(); }
    double getRecordingSampleRate() const noexcept    { return currentSampleRate; }
    const juce::AudioBuffer<float>& getRecordingBuffer() const noexcept { return recordingBuffer; }

private:
    //==============================================================================
    // Runs on the message thread. Used to flip the "record" parameter off when
    // the audio thread fills the buffer.
    void handleAsyncUpdate() override;

    //==============================================================================
    // Recording Buffer and playback declaration for recording audio from DAW into plugin.
    juce::AudioBuffer<float> recordingBuffer;
    float duration = 10.0f; // default buffer size of 10 seconds, adjust this in prepare to play to see a change.
    double currentSampleRate = 44100.0;

    // Audio thread only:
    int writtenSamples = 0;
    bool wasRecording = false;

    // Written by audio thread, readable from anywhere:
    std::atomic<int> recordedLength { 0 };

    // Parameter Layout.
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameters();

    // APVTS
    juce::AudioProcessorValueTreeState state;

    // All actual param values as atomic pointers from getRawParameterValue().
    std::atomic<float>* recordParameter;


    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (JuiceAudioProcessor)
};
