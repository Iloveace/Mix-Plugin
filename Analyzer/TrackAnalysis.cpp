#include "TrackAnalysis.h"
#include <algorithm>
#include <stdexcept>

namespace
{
std::size_t indexOf(TrackAnalysis::Source source)
{
    return source == TrackAnalysis::Source::reference ? 0 : 1;
}
}

TrackAnalysis::~TrackAnalysis()
{
    for (auto& generation : generations)
        ++generation;
    // Cancel child processes before any state they access is destroyed.
    pool.removeAllJobs(true, -1);
}

TrackAnalysis::Snapshot TrackAnalysis::get(Source source) const
{
    const juce::ScopedLock guard{lock};
    return results[indexOf(source)];
}

void TrackAnalysis::clear(Source source)
{
    const auto index{indexOf(source)};
    ++generations[index];
    const juce::ScopedLock guard{lock};
    const int revision{results[index].revision + 1};
    results[index] = {};
    results[index].revision = revision;
}

void TrackAnalysis::cancel(Source source)
{
    const auto index{indexOf(source)};
    ++generations[index];
    const juce::ScopedLock guard{lock};
    if (results[index].status == Status::running)
    {
        results[index].status = Status::cancelled;
        results[index].message = "Analysis cancelled";
        ++results[index].revision;
    }
}

void TrackAnalysis::start(Source source, const juce::File& file)
{
    const auto index{indexOf(source)};
    const int generation{++generations[index]};
    {
        const juce::ScopedLock guard{lock};
        const int revision{results[index].revision + 1};
        results[index] = {};
        results[index].status = Status::running;
        results[index].fileName = file.getFileName();
        results[index].message = "Queued / separating and analyzing. This can take several minutes.";
        results[index].revision = revision;
    }
    pool.addJob([this, source, file, generation] { run(source, file, generation); });
}

void TrackAnalysis::run(Source source, juce::File file, int generation)
{
    const auto index{indexOf(source)};
    const auto cancelled = [this, index, generation]
    {
        const auto* job{juce::ThreadPoolJob::getCurrentThreadPoolJob()};
        return generations[index].load() != generation || (job && job->shouldExit());
    };
    // Snapshot the selected audio into a private WAV so all supported imports
    // share the separators' WAV interface and a later file change can't alter a run.
    const juce::File temporary{juce::File::getSpecialLocation(juce::File::tempDirectory)
        .getChildFile("JuiceAnalysis-" + juce::Uuid{}.toString() + ".wav")};
    struct Cleanup { juce::File file; ~Cleanup() { file.deleteFile(); } };
    auto inputFile{std::make_shared<Cleanup>()};
    inputFile->file = temporary;

    try
    {
        if (cancelled())
            return;
        juce::AudioFormatManager formats{};
        formats.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader{formats.createReaderFor(file)};
        if (!reader || reader->sampleRate <= 0.0 || reader->lengthInSamples <= 0)
            throw std::runtime_error("Couldn't read the selected audio file");
        if (reader->numChannels < 1 || reader->numChannels > 2)
            throw std::runtime_error("Analysis supports mono or stereo files");
        if (reader->lengthInSamples / reader->sampleRate > 20.0 * 60.0)
            throw std::runtime_error("Choose an excerpt of 20 minutes or less");

        juce::WavAudioFormat wav{};
        auto stream{temporary.createOutputStream()};
        if (!stream)
            throw std::runtime_error("Couldn't create temporary WAV");
        std::unique_ptr<juce::AudioFormatWriter> writer{wav.createWriterFor(
            stream.get(), reader->sampleRate, reader->numChannels, 32, {}, 0)};
        if (!writer)
            throw std::runtime_error("Couldn't create WAV writer");
        stream.release();
        constexpr int blockSize{65536};
        juce::AudioBuffer<float> block{static_cast<int>(reader->numChannels), blockSize};
        for (juce::int64 position{}; position < reader->lengthInSamples;)
        {
            if (cancelled())
                return;
            const int count{static_cast<int>(std::min<juce::int64>(blockSize, reader->lengthInSamples - position))};
            if (!reader->read(&block, 0, count, position, true, true)
                || !writer->writeFromAudioSampleBuffer(block, 0, count))
                throw std::runtime_error("Couldn't write the audio snapshot");
            position += count;
        }
        writer.reset();
        reader.reset();
        if (cancelled())
            return;
        // Keep the snapshot WAV until the last tab/cache releases this Track.
        std::shared_ptr<const Track> track{new Track{temporary, cancelled},
            [inputFile](const Track* value) { delete value; }};
        const juce::ScopedLock guard{lock};
        if (cancelled())
            return;
        results[index].track = std::move(track);
        results[index].status = Status::ready;
        results[index].message = "Ready - all instrument and drum stems analyzed";
        ++results[index].revision;
    }
    catch (const std::exception& error)
    {
        const juce::ScopedLock guard{lock};
        if (cancelled())
            return;
        results[index].status = Status::failed;
        results[index].message = juce::String::fromUTF8(error.what());
        ++results[index].revision;
    }
}
