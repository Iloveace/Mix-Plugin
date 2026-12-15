/*
  ==============================================================================

    This file contains the basic framework code for a JUCE plugin processor.

  ==============================================================================
*/

#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Resampler.h"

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
    // for file io
    formatManager.registerBasicFormats();
}

JuiceAudioProcessor::~JuiceAudioProcessor()
{
    ++recordingAnalysisGeneration;   // and any recording analysis to drop its result

    ++loadGeneration;          // tell any running load / resample job to give up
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
    const double oldSampleRate = currentSampleRate.exchange (newSampleRate);

    // Allocate the recording buffer (allocation is fine here, never in processBlock).
    const int numChannels = juce::jmax (1, getTotalNumInputChannels());
    const int numSamples  = static_cast<int> (newSampleRate * duration);

    recordingBuffer.setSize (numChannels, numSamples);
    recordingBuffer.clear();

    writtenSamples = 0;
    wasRecording   = false;
    recordedLength = 0;

    // The DAW changed rate: a reference that was resampled for the old rate needs redoing.
    if (! juce::approximatelyEqual (oldSampleRate, newSampleRate))
        onSampleRateChanged();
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

    // Reference playback: replace the output with the reference track.
    // Comes after recording, so the recording still captures the DAW's input.
    if (referencePlaying.load())
    {
        if (restartPlayback.exchange (false))           // the message thread asked for a fresh start
            filePlayHeadPosition = 0;

        const auto* source     = playbackBuffer.load();
        const int sourceLength = source->getNumSamples();
        const int blockLength  = buffer.getNumSamples();
        const bool looping     = referenceLooping.load();
        int written = 0;                                // how much of this block is filled so far

        // Copy in pieces: when looping, the end of the file can fall in the middle of a block,
        // so we copy up to the end, jump back to the start, and keep filling.
        while (written < blockLength && sourceLength > 0)
        {
            if (filePlayHeadPosition >= sourceLength)
            {
                if (! looping)
                    break;                              // end of file, not looping: stop filling
                filePlayHeadPosition = 0;               // looping: back to the start
            }

            const int toCopy = juce::jmin (blockLength - written, sourceLength - filePlayHeadPosition);

            for (int ch = 0; ch < totalNumOutputChannels; ++ch)
            {
                const int sourceCh = juce::jmin (ch, source->getNumChannels() - 1);   // a mono file plays on both sides
                buffer.copyFrom (ch, written, *source, sourceCh, filePlayHeadPosition, toCopy);
            }

            written              += toCopy;
            filePlayHeadPosition += toCopy;
        }

        for (int ch = 0; ch < totalNumOutputChannels; ++ch)
            buffer.clear (ch, written, blockLength - written);          // silence after the end

        if (! looping && filePlayHeadPosition >= sourceLength)
            referencePlaying = false;                   // reached the end
    }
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

//==============================================================================
// Reference track loading
//
// Flow:  loadAudioFile()  (message thread)  ->  loadReferenceJob()  (background)
//        -> buildResampledReference()  (background)  ->  publish into `reference` under the lock
//
// Every job carries a "generation" number. Starting a new load (or a rate-change rebuild) bumps
// loadGeneration, which makes any older job notice it is stale and quietly drop its result.

JuiceAudioProcessor::ReferenceTrack JuiceAudioProcessor::getReferenceTrack() const
{
    const juce::ScopedLock sl (referenceLock);
    return reference;                       // copies two shared_ptrs and two Strings, cheap
}

void JuiceAudioProcessor::loadAudioFile (const juce::File& file)
{
    trackAnalysis.clear(TrackAnalysis::Source::reference);
    const int generation = ++loadGeneration;

    {
        // Show "loading" straight away and drop the previous reference.
        const juce::ScopedLock sl (referenceLock);
        selectedReferenceFile = file;
        ReferenceTrack t;
        t.status   = ReferenceTrack::Status::loading;
        t.fileName = file.getFileName();
        t.revision = reference.revision + 1;
        reference  = std::move (t);
    }

    isFileLoaded = false;
    loadPool.addJob ([this, file, generation] { loadReferenceJob (file, generation); });
}

//==============================================================================
// Recording analysis
//
// Flow:  analyzeRecording()  (message thread: copies the recording)
//        -> job on loadPool  (background: ProWav measures the copy)
//        -> publish into `recordingAnalysis` under the lock; pages poll getRecordingAnalysis()

juce::String JuiceAudioProcessor::analyzeRecording()
{
    if (recordParameter->load() > 0.5f)
        return "Stop recording first";        // the audio thread is still writing the buffer

    const int length = recordedLength.load();
    if (length <= 0)
        return "Nothing recorded yet";

    // Copy the valid part now, on the message thread, so a new take can start straight away
    // without changing the audio being measured.
    const int numChannels = juce::jmin (2, recordingBuffer.getNumChannels());
    auto copy = std::make_shared<juce::AudioBuffer<float>> (numChannels, length);
    for (int ch = 0; ch < numChannels; ++ch)
        copy->copyFrom (ch, 0, recordingBuffer, ch, 0, length);

    const double rate = currentSampleRate.load();
    const int generation = ++recordingAnalysisGeneration;

    {
        const juce::ScopedLock sl (recordingAnalysisLock);
        recordingAnalysis.status  = RecordingAnalysis::Status::running;
        recordingAnalysis.message = "Analyzing " + juce::String (length / rate, 1) + " s of recording...";
        ++recordingAnalysis.revision;
    }

    loadPool.addJob ([this, copy, length, rate, generation]
    {
        std::shared_ptr<const ProWav> measured;
        juce::String error;

        try
        {
            measured = std::make_shared<const ProWav> (*copy, length, rate);
        }
        catch (const std::exception& e)
        {
            error = juce::String::fromUTF8 (e.what());
        }

        const juce::ScopedLock sl (recordingAnalysisLock);
        if (recordingAnalysisGeneration.load() != generation)
            return;                           // a newer analysis has started: drop this result

        recordingAnalysis.status  = measured != nullptr ? RecordingAnalysis::Status::ready
                                                        : RecordingAnalysis::Status::failed;
        recordingAnalysis.message = measured != nullptr ? "Ready (" + juce::String (length / rate, 1) + " s)"
                                                        : "Analysis failed: " + error;
        recordingAnalysis.audio   = measured;
        ++recordingAnalysis.revision;
    });

    return {};
}

JuiceAudioProcessor::RecordingAnalysis JuiceAudioProcessor::getRecordingAnalysis() const
{
    const juce::ScopedLock sl (recordingAnalysisLock);
    return recordingAnalysis;
}

juce::String JuiceAudioProcessor::analyzeReferenceAndRecording()
{
    juce::StringArray problems;

    // Reference: stem separation takes minutes, so only start it if there's no usable result.
    // (Loading a new reference clears the old result, so "ready" always means the current file.)
    const auto referenceStatus = trackAnalysis.get (TrackAnalysis::Source::reference).status;
    if (getReferenceTrack().status != ReferenceTrack::Status::ready)
        problems.add ("Load a reference first");
    else if (referenceStatus != TrackAnalysis::Status::ready && referenceStatus != TrackAnalysis::Status::running)
        analyzeReference();

    const auto recordingProblem = analyzeRecording();
    if (recordingProblem.isNotEmpty())
        problems.add (recordingProblem);

    return problems.joinIntoString ("\n");
}

void JuiceAudioProcessor::analyzeReference()
{
    juce::File file{};
    {
        const juce::ScopedLock guard{referenceLock};
        if (reference.status != ReferenceTrack::Status::ready)
            return;
        file = selectedReferenceFile;
    }
    trackAnalysis.start(TrackAnalysis::Source::reference, file);
}

void JuiceAudioProcessor::loadReferenceJob (juce::File file, int generation)
{
    const juce::String name = file.getFileName();

    std::unique_ptr<juce::AudioFormatReader> reader (formatManager.createReaderFor (file));

    if (reader == nullptr)
    {
        publishReferenceFailure (generation, name, "Couldn't open this file (unsupported format?)");
        return;
    }

    constexpr double maxSeconds = 20.0 * 60.0;      // sanity limit: protects memory (float stereo is ~23 MB per minute at 48 kHz)

    if (reader->lengthInSamples <= 0 || reader->numChannels == 0 || reader->sampleRate <= 0.0)
    {
        publishReferenceFailure (generation, name, "This file contains no audio");
        return;
    }

    if ((double) reader->lengthInSamples / reader->sampleRate > maxSeconds)
    {
        publishReferenceFailure (generation, name, "File is too long (limit is 20 minutes)");
        return;
    }

    // Keep at most 2 channels. Mono stays mono.
    const int numChannels = (int) juce::jmin (2u, reader->numChannels);
    const int numSamples  = (int) reader->lengthInSamples;

    auto original = std::make_shared<juce::AudioBuffer<float>> (numChannels, numSamples);

    if (! reader->read (original.get(), 0, numSamples, 0, true, true))
    {
        publishReferenceFailure (generation, name, "Error while reading the file");
        return;
    }

    buildResampledReference (original, reader->sampleRate, name, generation);
}

void JuiceAudioProcessor::rebuildReferenceJob (int generation)
{
    std::shared_ptr<const juce::AudioBuffer<float>> original;
    double originalRate = 0.0;
    juce::String name;

    {
        const juce::ScopedLock sl (referenceLock);

        if (reference.status != ReferenceTrack::Status::ready || reference.original == nullptr)
            return;

        original     = reference.original;
        originalRate = reference.originalSampleRate;
        name         = reference.fileName;
    }

    buildResampledReference (original, originalRate, name, generation);
}

// Converts `original` to the DAW's current sample rate (if different) and publishes the result.
void JuiceAudioProcessor::buildResampledReference (std::shared_ptr<const juce::AudioBuffer<float>> original,
                                                   double originalRate, juce::String name, int generation)
{
    auto cancelled = [this, generation] { return loadGeneration.load() != generation; };

    for (;;)
    {
        if (cancelled())
            return;

        const double targetRate = currentSampleRate.load();
        std::shared_ptr<const juce::AudioBuffer<float>> audio = original;

        if (! juce::approximatelyEqual (originalRate, targetRate))
        {
            audio = Resampler::resample (*original, originalRate, targetRate, cancelled);

            if (audio == nullptr)       // cancelled part-way
                return;
        }

        const juce::ScopedLock sl (referenceLock);

        if (cancelled())
            return;

        // The DAW changed rate while we were resampling: go round again with the new rate.
        if (! juce::approximatelyEqual (targetRate, currentSampleRate.load()))
            continue;

        ReferenceTrack t;
        t.status             = ReferenceTrack::Status::ready;
        t.fileName           = name;
        t.original           = original;
        t.originalSampleRate = originalRate;
        t.audio              = audio;
        t.sampleRate         = targetRate;
        t.revision           = reference.revision + 1;
        reference            = std::move (t);

        isFileLoaded = true;
        return;
    }
}

void JuiceAudioProcessor::publishReferenceFailure (int generation, const juce::String& name, const juce::String& message)
{
    const juce::ScopedLock sl (referenceLock);

    if (loadGeneration.load() != generation)
        return;                             // a newer load has already replaced this one

    ReferenceTrack t;
    t.status   = ReferenceTrack::Status::failed;
    t.fileName = name;
    t.message  = message;
    t.revision = reference.revision + 1;
    reference  = std::move (t);

    isFileLoaded = false;
}

// Called from prepareToPlay when the DAW's sample rate changed.
void JuiceAudioProcessor::onSampleRateChanged()
{
    const juce::ScopedLock sl (referenceLock);

    // Nothing loaded: nothing to do. Still loading: that job re-checks the rate before it publishes.
    if (reference.status != ReferenceTrack::Status::ready)
        return;

    if (juce::approximatelyEqual (reference.sampleRate, currentSampleRate.load()))
        return;

    const int generation = ++loadGeneration;
    loadPool.addJob ([this, generation] { rebuildReferenceJob (generation); });
}

// Creates parameters for the plugin.
juce::AudioProcessorValueTreeState::ParameterLayout JuiceAudioProcessor::createParameters()
{
    // Version hint of one for now.
    return {std::make_unique<juce::AudioParameterBool>(juce::ParameterID {"record", 1}, "Record", false)};
}

// Reference playback (message thread). Hands the audio thread a pointer to the reference audio.
void JuiceAudioProcessor::startReferencePlayback()
{
    const auto ref = getReferenceTrack();               // takes the lock: fine, we're on the message thread

    if (ref.status != ReferenceTrack::Status::ready || ref.audio == nullptr)
        return;                                         // nothing loaded yet

    previousPlaybackAudio = playbackAudio;              // don't free the old buffer yet: the audio thread
    // may be in the middle of a block reading it
    playbackAudio  = ref.audio;                         // we own the new one now
    playbackBuffer = playbackAudio.get();               // plain pointer for the audio thread
    restartPlayback  = true;                            // "go back to the start"
    referencePlaying = true;                            // flip the switch LAST, once everything is ready
}
