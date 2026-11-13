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
                       ), state(*this, nullptr, "parameters", createParameters())
                        , recordParameter(state.getRawParameterValue("record"))
#endif
{
}

JuiceAudioProcessor::~JuiceAudioProcessor()
{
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
void JuiceAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    // Use this method as the place to do any pre-playback
    // initialisation that you need..
    srate = static_cast<int>(sampleRate);

    // Get number of channels.
    const int numInputs = getTotalNumInputChannels();
    const int numOutputs = getTotalNumOutputChannels();

    // Allocate the recording Buffer.
    recordingBuffer = juce::AudioBuffer<float>(numOutputs, static_cast<int>(srate * duration));
    auto readPointer = recordingBuffer.getReadPointer (0);
    auto writePointer = recordingBuffer.getWritePointer (0);
    writtenSamples = 0;

    // Recording Duration in seconds.
    duration = 10.0f;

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

    // Set parameters.
    // Is the user recording DAW Audio?
    bool recordOn = *recordParameter > 0.5f;

    // This is the place where you'd normally do the guts of your plugin's
    // audio processing...
    // Make sure to reset the state if your inner loop is processing
    // the samples and the outer loop is handling the channels.
    // Alternatively, you can process the samples with the channels
    // interleaved by keeping the same state.
    for (int sample = 0; sample < buffer.getNumSamples(); sample++)
    {
        // Buffer is the audio buffer from the DAW
        // Recording Buffer is the one we are to write to.

        // If we are recording...
        if (recordOn) {
            // Iterate over the channels
            for (int channel = 0; channel < totalNumInputChannels; channel++) {

                // Write pointer is the start of where we are writing to, the recording buffer.
                // Read pointer is the start of the host's audio biffer
                auto* writePointer = recordingBuffer.getWritePointer (channel);
                auto* readPointer = buffer.getReadPointer (channel);

                // Copy the sample from the read buffer into the write buffer
                writePointer[writtenSamples] = readPointer[sample];

                // If the recording buffer is full:
               if (writtenSamples >= recordingBuffer.getNumSamples()) {
                    // Make sure we automatically turn off recording.
                    recordOn = false;
                   writtenSamples = 0;
                }
            }
            writtenSamples++;
            //Attempting push again
        }
    }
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
AudioProcessorValueTreeState::ParameterLayout JuiceAudioProcessor::createParameters() {
    // Version hint of one for now.
    return {std::make_unique<juce::AudioParameterBool>(ParameterID {"record", 1}, "Record", false)};
}
