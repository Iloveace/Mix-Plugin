/*
  ==============================================================================

    This file contains the basic framework code for a JUCE plugin processor.

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include <functional>
#include <memory>
#include "TrackAnalysis.h"
#include "StemAudioCache.h"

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
    double getRecordingSampleRate() const noexcept    { return currentSampleRate.load(); }
    const juce::AudioBuffer<float>& getRecordingBuffer() const noexcept { return recordingBuffer; }

    //==============================================================================
    // Reference track (audio loaded from a file on disk).
    //
    // The file is read and resampled to the DAW's sample rate on a background thread.
    // getReferenceTrack() hands back a snapshot that is safe to use from any thread: the
    // audio is held by shared_ptr, so it stays valid even if a new file is loaded meanwhile.
    struct ReferenceTrack
    {
        enum class Status { empty, loading, ready, failed };

        Status status = Status::empty;
        juce::String fileName;                 // shown in the UI
        juce::String message;                  // error text when status == failed

        std::shared_ptr<const juce::AudioBuffer<float>> original;   // exactly as stored in the file
        double originalSampleRate = 0.0;

        std::shared_ptr<const juce::AudioBuffer<float>> audio;      // at the DAW rate. Same object as `original` if the rates match
        double sampleRate = 0.0;                                    // sample rate of `audio`

        int revision = 0;                      // bumps on every change, handy for "do I need to repaint?"
    };

    void loadAudioFile (const juce::File& file);        // returns immediately; loads in the background
    ReferenceTrack getReferenceTrack() const;           // thread-safe snapshot
    juce::String getReferenceFileWildcard() const       { return formatManager.getWildcardForAllFormats(); }
    void analyzeReference();

    //==============================================================================
    // Recording analysis. The recording is measured as it is (no stem separation) and compared
    // with the reference stem chosen on each tab. Results are published like TrackAnalysis:
    // a snapshot with a revision number that the pages poll.
    struct RecordingAnalysis
    {
        enum class Status { empty, running, ready, failed };

        Status status = Status::empty;
        juce::String message;
        std::shared_ptr<const ProWav> audio;    // measurements of the recording, when ready
        int revision = 0;
    };

    // Message thread. Measures what's in the recording buffer on a background thread.
    // Returns an empty string on success, otherwise the reason it couldn't start.
    juce::String analyzeRecording();
    RecordingAnalysis getRecordingAnalysis() const;     // thread-safe snapshot

    // Message thread. What every tab's Analyze button does: starts the reference analysis
    // (stem separation) if it hasn't been done for the current reference, and measures the
    // recording. Returns the reasons for anything that couldn't start (empty if all is well).
    juce::String analyzeReferenceAndRecording();
    TrackAnalysis& getTrackAnalysis() { return trackAnalysis; }
    StemAudioCache& getStemAudioCache() { return stemAudioCache; }


    //==============================================================================
    // Reference playback. Call these from the message thread (button clicks).
    // While playing, the plugin's output is replaced by the reference track.
    void startReferencePlayback();
    void stopReferencePlayback()                        { referencePlaying = false; }
    bool isReferencePlaying() const noexcept            { return referencePlaying.load(); }
    void setReferenceLooping (bool shouldLoop) noexcept { referenceLooping = shouldLoop; }
    bool isReferenceLooping() const noexcept            { return referenceLooping.load(); }

    // Allows stem info to be taken from input page and utilized elsewhere
    void setSelectedStem (const juce::String& stem)     { selectedStem = stem; }
    juce::String getSelectedStem() const                { return selectedStem; }

private:
    //==============================================================================
    // Runs on the message thread. Used to flip the "record" parameter off when
    // the audio thread fills the buffer.
    void handleAsyncUpdate() override;

    //==============================================================================
    // Recording Buffer and playback declaration for recording audio from DAW into plugin.
    juce::AudioBuffer<float> recordingBuffer;
    float duration = 300.0f; // recording buffer length in seconds (5 minutes). Allocated in prepareToPlay.
    std::atomic<double> currentSampleRate { 44100.0 };   // written by prepareToPlay, read by the UI / loader

    // File IO tools
    juce::AudioFormatManager formatManager;
    std::atomic<bool> isFileLoaded { false };

    // Reference playback.
    // The message thread owns the buffer (shared_ptr keeps it alive); the audio thread only gets
    // a plain pointer through an atomic, so it never waits and never frees memory.
    std::shared_ptr<const juce::AudioBuffer<float>> playbackAudio;           // message thread
    std::shared_ptr<const juce::AudioBuffer<float>> previousPlaybackAudio;   // message thread: keeps the last buffer alive a little longer
    std::atomic<const juce::AudioBuffer<float>*> playbackBuffer { nullptr }; // read by the audio thread
    std::atomic<bool> referencePlaying { false };                            // on/off switch, both threads
    std::atomic<bool> restartPlayback  { false };                            // "start from the beginning" note to the audio thread
    std::atomic<bool> referenceLooping { false };                            // set by the Loop button, read by the audio thread
    int filePlayHeadPosition = 0;                                            // audio thread only: playback bookmark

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

    //==============================================================================
    // Reference-track loading (see loadAudioFile)
    mutable juce::CriticalSection referenceLock;          // guards `reference`
    ReferenceTrack reference;
    juce::File selectedReferenceFile{}; // Guarded by referenceLock.
    TrackAnalysis trackAnalysis{};
    StemAudioCache stemAudioCache{};

    // Recording analysis (see analyzeRecording)
    mutable juce::CriticalSection recordingAnalysisLock;  // guards recordingAnalysis
    RecordingAnalysis recordingAnalysis;
    std::atomic<int> recordingAnalysisGeneration { 0 };   // bumped to drop results of older jobs
    std::atomic<int> loadGeneration { 0 };                // bumped to cancel older load / resample jobs

    void loadReferenceJob (juce::File file, int generation);                 // background thread
    void rebuildReferenceJob (int generation);                               // background thread
    void buildResampledReference (std::shared_ptr<const juce::AudioBuffer<float>> original,
                                  double originalRate, juce::String name, int generation);   // background thread
    void publishReferenceFailure (int generation, const juce::String& name, const juce::String& message);
    void onSampleRateChanged();

    juce::String selectedStem { "Other" };

    // Keep this LAST: members are destroyed in reverse order, so the pool (and any running job)
    // is shut down before the things the jobs use.
    juce::ThreadPool loadPool { 1 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (JuiceAudioProcessor)
};
