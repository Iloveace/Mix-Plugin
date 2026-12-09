/*
  ==============================================================================

    This file contains the basic framework code for a JUCE plugin processor.

  ==============================================================================
*/

#include "PluginProcessor.h"
#include "PluginEditor.h"

//==============================================================================
// Perhaps we should add an undo manager? (where the nullptr is in the init list)
JuiceAudioProcessor::JuiceAudioProcessor()
#ifndef JucePlugin_PreferredChannelConfigurations
     : AudioProcessor (BusesProperties()
                     #if ! JucePlugin_IsMidiEffect
                      #if ! JucePlugin_IsSynth
                       .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                      #endif
                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                     #endif
                       ),
#else
     : AudioProcessor(),
#endif
       state (*this, nullptr, "parameters", createParameters()),
       recordParameter (state.getRawParameterValue ("record"))
{
}

JuiceAudioProcessor::~JuiceAudioProcessor()
{
    cancelPendingUpdate();
}

//==============================================================================
const juce::String JuiceAudioProcessor::getName() const
{
    return JucePlugin_Name;
}

bool JuiceAudioProcessor::acceptsMidi() const
{
   #if JucePlugin_WantsMidiInput
    return true;
   #else
    return false;
   #endif
}

bool JuiceAudioProcessor::producesMidi() const
{
   #if JucePlugin_ProducesMidiOutput
    return true;
   #else
    return false;
   #endif
}

bool JuiceAudioProcessor::isMidiEffect() const
{
   #if JucePlugin_IsMidiEffect
    return true;
   #else
    return false;
   #endif
}

double JuiceAudioProcessor::getTailLengthSeconds() const
{
    return 0.0;
}

int JuiceAudioProcessor::getNumPrograms()
{
    return 1;   // NB: some hosts don't cope very well if you tell them there are 0 programs,
                // so this should be at least 1, even if you're not really implementing programs.
}

int JuiceAudioProcessor::getCurrentProgram()
{
    return 0;
}

void JuiceAudioProcessor::setCurrentProgram (int index)
{
}

const juce::String JuiceAudioProcessor::getProgramName (int index)
{
    return {};
}

void JuiceAudioProcessor::changeProgramName (int index, const juce::String& newName)
{
}

//==============================================================================
//==============================================================================
void JuiceAudioProcessor::prepareToPlay (double newSampleRate, int /*samplesPerBlock*/)
{
    currentSampleRate = newSampleRate;

    // Allocate the recording buffer (allocation is fine here, never in processBlock).
    const int numChannels = juce::jmax (1, getTotalNumInputChannels());
    const int numSamples  = static_cast<int> (currentSampleRate * duration);

    recordingBuffer.setSize (numChannels, numSamples);
    recordingBuffer.clear();

    writtenSamples = 0;
    wasRecording   = false;
    recordedLength = 0;
}

void JuiceAudioProcessor::releaseResources()
{
    // When playback stops, you can use this as an opportunity to free up any
    // spare memory, etc.
}

#ifndef JucePlugin_PreferredChannelConfigurations
bool JuiceAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
  #if JucePlugin_IsMidiEffect
    juce::ignoreUnused (layouts);
    return true;
  #else
    // This is the place where you check if the layout is supported.
    // In this template code we only support mono or stereo.
    // Some plugin hosts, such as certain GarageBand versions, will only
    // load plugins that support stereo bus layouts.
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::mono()
     && layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;

    // This checks if the input layout matches the output layout
   #if ! JucePlugin_IsSynth
    if (layouts.getMainOutputChannelSet() != layouts.getMainInputChannelSet())
        return false;
   #endif

    return true;
  #endif
}
#endif

void JuiceAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;
    auto totalNumInputChannels  = getTotalNumInputChannels();
    auto totalNumOutputChannels = getTotalNumOutputChannels();

    // In case we have more outputs than inputs, this code clears any output
    // channels that didn't contain input data, (because these aren't
    // guaranteed to be empty - they may contain garbage).
    // This is here to avoid people getting screaming feedback
    // when they first compile a plugin, but obviously you don't need to keep
    // this code if your algorithm always overwrites all the output channels.
    for (auto i = totalNumInputChannels; i < totalNumOutputChannels; ++i)
        buffer.clear (i, 0, buffer.getNumSamples());

    // Is the user recording DAW audio?
    const bool recordNow = recordParameter->load() > 0.5f;

    // Just pressed Record: start a fresh take.
    if (recordNow && ! wasRecording)
    {
        writtenSamples = 0;
        recordedLength = 0;
    }

    if (recordNow)
    {
        const int room   = recordingBuffer.getNumSamples() - writtenSamples;
        const int toCopy = juce::jmax (0, juce::jmin (buffer.getNumSamples(), room));

        if (toCopy > 0)
        {
            const int numChannelsToCopy = juce::jmin (recordingBuffer.getNumChannels(),
                                                      totalNumInputChannels);

            for (int ch = 0; ch < numChannelsToCopy; ++ch)
                recordingBuffer.copyFrom (ch, writtenSamples, buffer, ch, 0, toCopy);

            writtenSamples += toCopy;
            recordedLength  = writtenSamples;
        }

        // Buffer full: ask the message thread to switch the parameter off.
        if (writtenSamples >= recordingBuffer.getNumSamples())
            triggerAsyncUpdate();
    }

    wasRecording = recordNow;
}

//==============================================================================
// Message thread. Un-toggles the Record button when the buffer is full.
void JuiceAudioProcessor::handleAsyncUpdate()
{
    if (auto* p = state.getParameter ("record"))
        p->setValueNotifyingHost (0.0f);
}

//==============================================================================
bool JuiceAudioProcessor::hasEditor() const
{
    return true; // (change this to false if you choose to not supply an editor)
}

juce::AudioProcessorEditor* JuiceAudioProcessor::createEditor()
{
    return new JuiceAudioProcessorEditor (*this);
}

//==============================================================================
void JuiceAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    // You should use this method to store your parameters in the memory block.
    // You could do that either as raw data, or use the XML or ValueTree classes
    // as intermediaries to make it easy to save and load complex data.
}

void JuiceAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    // You should use this method to restore your parameters from this memory block,
    // whose contents will have been created by the getStateInformation() call.
}

//==============================================================================
// This creates new instances of the plugin..
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new JuiceAudioProcessor();
}

// Creates parameters for the plugin.
juce::AudioProcessorValueTreeState::ParameterLayout JuiceAudioProcessor::createParameters()
{
    // Version hint of one for now.
    return {std::make_unique<juce::AudioParameterBool>(juce::ParameterID {"record", 1}, "Record", false)};
}
