#include "StemAudioCache.h"
#include <cmath>
#include <limits>
#include <stdexcept>

StemAudioCache::StemAudioCache(std::size_t budgetBytes) : budget{budgetBytes} {}

std::shared_ptr<const StemAudioCache::Audio> StemAudioCache::load(
    std::shared_ptr<const Track> track, Track::Stem stem)
{
    if (!track || !track->getStem(stem).isAnalyzed())
        throw std::runtime_error("Separate the track before loading a stem");

    // Serialize loads so simultaneous requests share one allocation/read.
    const juce::ScopedLock guard{lock};
    for (auto it{entries.begin()}; it != entries.end();)
    {
        if (it->shared.expired()) { it = entries.erase(it); continue; }
        if (it->track == track.get() && it->stem == stem)
        {
            auto audio{it->shared.lock()};
            entries.splice(entries.begin(), entries, it);
            return audio;
        }
        ++it;
    }

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader{formats.createReaderFor(track->getStem(stem).getFile())};
    if (!reader || reader->numChannels < 1 || reader->numChannels > 2
        || reader->lengthInSamples <= 0 || reader->lengthInSamples > std::numeric_limits<int>::max()
        || !std::isfinite(reader->sampleRate) || reader->sampleRate <= 0)
        throw std::runtime_error("Couldn't load stem audio");

    const auto bytes{static_cast<std::size_t>(reader->lengthInSamples) * reader->numChannels * sizeof(float)};
    std::size_t retainedBytes{};
    for (const auto& entry : entries) if (entry.retained) retainedBytes += entry.bytes;
    // External readers may keep a buffer alive; eviction never invalidates them.
    for (auto it{entries.rbegin()}; it != entries.rend() && retainedBytes + bytes > budget; ++it)
        if (it->retained) { retainedBytes -= it->bytes; it->retained.reset(); }

    auto audio{std::make_shared<Audio>()};
    audio->owner = std::move(track);
    audio->sampleRate = reader->sampleRate;
    audio->samples.setSize(static_cast<int>(reader->numChannels), static_cast<int>(reader->lengthInSamples));
    if (!reader->read(&audio->samples, 0, audio->samples.getNumSamples(), 0, true, true))
        throw std::runtime_error("Couldn't read stem samples");
    entries.push_front({audio->owner.get(), stem, audio, bytes <= budget ? audio : nullptr, bytes});
    return audio;
}
