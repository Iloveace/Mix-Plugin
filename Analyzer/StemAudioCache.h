#pragma once
#include "Track.h"
#include <list>
#include <memory>

// Shared by all tabs. Call load() on a worker, never the UI/audio thread.
class StemAudioCache
{
public:
    struct Audio
    {
        std::shared_ptr<const Track> owner;
        juce::AudioBuffer<float> samples;
        double sampleRate{};
    };

    explicit StemAudioCache(std::size_t budgetBytes = 256u * 1024u * 1024u);
    std::shared_ptr<const Audio> load(std::shared_ptr<const Track> track, Track::Stem stem);

private:
    struct Entry
    {
        const Track* track{};
        Track::Stem stem{};
        std::weak_ptr<const Audio> shared;
        std::shared_ptr<const Audio> retained;
        std::size_t bytes{};
    };
    juce::CriticalSection lock;
    std::list<Entry> entries; // Most recently used first.
    std::size_t budget{};
};
