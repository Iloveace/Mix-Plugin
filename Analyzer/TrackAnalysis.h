#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include "Track.h"
#include <array>
#include <atomic>

// Processor-owned service. Results outlive the editor and are immutable once published.
class TrackAnalysis
{
public:
    enum class Source { reference, mix };
    enum class Status { empty, running, ready, failed, cancelled };

    struct Snapshot
    {
        Status status{Status::empty};
        juce::String fileName;
        juce::String message;
        std::shared_ptr<const Track> track{};
        int revision{};
    };

    ~TrackAnalysis();
    void start(Source source, const juce::File& file);
    void cancel(Source source);
    void clear(Source source);
    Snapshot get(Source source) const;

private:
    void run(Source source, juce::File file, int generation);
    mutable juce::CriticalSection lock{};
    std::array<Snapshot, 2> results{};
    std::array<std::atomic<int>, 2> generations{};
    juce::ThreadPool pool{1};
};
