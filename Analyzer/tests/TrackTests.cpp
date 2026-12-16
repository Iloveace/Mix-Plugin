#include "Track.h"
#include "TrackAnalysis.h"
#include "SeparatorResources.h"
#include "StemAudioCache.h"
#include "SpectrumAnalyzer.h"
#include "FrequencyBands.h"
#include "Resampler.h"
#include <future>
#include <functional>
#include <cmath>
#include <iostream>
#include <limits>
#include <memory>
#include <stdexcept>
#include <chrono>
#include <thread>

namespace
{
void require(bool condition, const char* message)
{
    if (!condition)
        throw std::runtime_error(message);
}

void near(double actual, double expected, double tolerance, const char* message)
{
    require(std::isfinite(actual) && std::abs(actual - expected) < tolerance, message);
}

void mustThrow(const std::function<void()>& action, const char* message)
{
    bool threw{};
    try { action(); } catch (const std::exception&) { threw = true; }
    require(threw, message);
}

void writeTone(const juce::File& file, float gain, int channels = 2, int frames = 44100,
               float secondHalfGain = -1.0f)
{
    require(file.getParentDirectory().createDirectory().wasOk(), "Create fixture directory");
    juce::AudioBuffer<float> samples{channels, frames};
    for (int channel{}; channel < channels; ++channel)
        for (int i{}; i < frames; ++i)
            samples.setSample(channel, i,
                (secondHalfGain >= 0.0f && i >= frames / 2 ? secondHalfGain : gain)
                * std::sin(2.0 * juce::MathConstants<double>::pi * 1000.0 * i / 44100.0));
    juce::WavAudioFormat format{};
    auto stream{file.createOutputStream()};
    require(stream != nullptr, "Create WAV stream");
    require(stream->setPosition(0) && stream->truncate().wasOk(), "Replace WAV fixture");
    std::unique_ptr<juce::AudioFormatWriter> writer{
        format.createWriterFor(stream.get(), 44100.0, static_cast<unsigned int>(channels), 24, {}, 0)
    };
    require(writer != nullptr, "Create WAV writer");
    stream.release(); // writer owns the stream after successful creation
    require(writer->writeFromAudioSampleBuffer(samples, 0, frames), "Write WAV samples");
}

void writeTrack(const juce::File& directory, float gain)
{
    writeTone(directory.getChildFile("mix.wav"), 0.8f * gain);
    writeTone(directory.getChildFile("vocals.wav"), 0.4f * gain);
    writeTone(directory.getChildFile("bass.wav"), 0.2f * gain);
    writeTone(directory.getChildFile("other.wav"), 0.1f * gain);
    writeTone(directory.getChildFile("drums.wav"), 0.2f * gain);
    int index{1};
    for (const auto* name : {"crash.wav", "hi_hat.wav", "kick.wav", "ride.wav", "snare.wav", "toms.wav"})
        writeTone(directory.getChildFile("drum_stems").getChildFile(name), gain * 0.02f * index++);
}

void checkResources()
{
    for (const auto* model : {"htdemucs.onnx", "htdemucs.json", "mdx23c_drumsep.onnx"})
        require(SeparatorResources::getModel(model).existsAsFile(), "Packaged model missing");
    for (const auto* name : {"demucs-onnx", "drumsep-onnx"})
    {
        juce::ChildProcess process{};
        require(process.start(juce::StringArray{SeparatorResources::getTool(name).getFullPathName(), "--devices"}),
                "Packaged helper didn't start");
        const auto output{process.readAllProcessOutput()};
        require(process.waitForProcessToFinish(-1) && process.getExitCode() == 0,
                "Packaged helper failed to load its runtime libraries");
        std::cout << output << '\n';
    }
}

TrackAnalysis::Snapshot waitForAnalysis(TrackAnalysis& service, TrackAnalysis::Source source,
                                       int timeoutSeconds = 30)
{
    const auto deadline{std::chrono::steady_clock::now() + std::chrono::seconds{timeoutSeconds}};
    while (std::chrono::steady_clock::now() < deadline)
    {
        auto result{service.get(source)};
        if (result.status != TrackAnalysis::Status::running)
            return result;
        std::this_thread::sleep_for(std::chrono::milliseconds{50});
    }
    throw std::runtime_error("Timed out waiting for background analysis");
}
}

int main(int argc, char* argv[])
{
    try
    {
        if (argc > 1 && juce::String{argv[1]} == "--resources")
        {
            checkResources();
            std::cout << "PASS: packaged resources and native helper runtime loading\n";
            return 0;
        }

        const juce::File fixtures{juce::File::getSpecialLocation(juce::File::tempDirectory)
            .getChildFile("JuiceTrackTests-" + juce::Uuid{}.toString())};
        struct Cleanup { juce::File directory; ~Cleanup() { directory.deleteRecursively(); } } cleanup{fixtures};
        const juce::File source{fixtures.getChildFile("source")};
        const juce::File reference{fixtures.getChildFile("reference")};
        writeTrack(source, 1.0f);
        writeTrack(reference, 0.5f);

        if (argc > 1 && juce::String{argv[1]} == "--service")
        {
            TrackAnalysis service{};
            service.start(TrackAnalysis::Source::reference, source.getChildFile("mix.wav"));
            auto result{waitForAnalysis(service, TrackAnalysis::Source::reference, 600)};
            require(result.status == TrackAnalysis::Status::ready && result.track != nullptr,
                    result.message.toRawUTF8());
            require(result.track->getLoudnessRanking().size() == 4, "Background main stem results");
            require(result.track->getLoudnessRanking(true).size() == 6, "Background drum stem results");
            near(result.track->getStem(Track::Stem::fullMix).getRmsDbFS(), -4.9485, 0.01,
                 "Snapshot preserves original levels");
            const auto snapshotFile{result.track->getStem(Track::Stem::fullMix).getFile()};
            require(snapshotFile.existsAsFile(), "Full mix remains readable after analysis");
            service.clear(TrackAnalysis::Source::reference);
            {
                StemAudioCache cache;
                auto audio{cache.load(result.track, Track::Stem::fullMix)};
                result.track.reset();
                require(snapshotFile.existsAsFile() && audio->samples.getNumSamples() > 0,
                        "Tab/cache retains the snapshot after the source changes");
            }
            require(!snapshotFile.existsAsFile(), "Snapshot is removed when the last reader releases it");

            service.start(TrackAnalysis::Source::mix, source.getChildFile("mix.wav"));
            std::this_thread::sleep_for(std::chrono::seconds{2});
            service.cancel(TrackAnalysis::Source::mix);
            require(service.get(TrackAnalysis::Source::mix).status == TrackAnalysis::Status::cancelled,
                    "Cancellation updates published status");
            service.start(TrackAnalysis::Source::mix, source.getChildFile("missing.wav"));
            auto failure{waitForAnalysis(service, TrackAnalysis::Source::mix, 60)};
            require(failure.status == TrackAnalysis::Status::failed && !failure.track,
                    "Cancelled process exits and worker handles the next request");
            std::cout << "PASS: plugin background service, separation, levels, cancellation and recovery\n";
            return 0;
        }

        {
            TrackAnalysis service{};
            service.start(TrackAnalysis::Source::reference, source.getChildFile("missing.wav"));
            const auto failure{waitForAnalysis(service, TrackAnalysis::Source::reference)};
            require(failure.status == TrackAnalysis::Status::failed && failure.message.isNotEmpty(),
                    "Background input failures are reported");
            service.clear(TrackAnalysis::Source::reference);
            require(service.get(TrackAnalysis::Source::reference).status == TrackAnalysis::Status::empty,
                    "Changing reference clears stale results");
            mustThrow([&] { Track cancelled{source.getChildFile("mix.wav"), [] { return true; }}; },
                      "Track respects cancellation before launching helpers");
        }

        if (argc > 1 && juce::String{argv[1]} == "--separate")
        {
            Track separated{source.getChildFile("mix.wav")};
            require(separated.getLoudnessRanking().size() == 4, "Four main stems");
            require(separated.getLoudnessRanking(true).size() == 6, "Six drum stems");
            std::cout << "PASS: end-to-end packaged main/drum separation and analysis\n";
            return 0;
        }

        using Stem = Track::Stem;
        Track mix{source.getChildFile("mix.wav"), source};
        Track ref{reference.getChildFile("mix.wav"), reference};
        {
            auto sharedTrack{std::make_shared<Track>(source.getChildFile("mix.wav"), source)};
            // One-buffer budget forces eviction while another tab still reads.
            StemAudioCache cache{44100u * 2u * sizeof(float)};
            auto first{cache.load(sharedTrack, Stem::vocals)};
            auto concurrent{std::async(std::launch::async, [&] { return cache.load(sharedTrack, Stem::vocals); })};
            require(concurrent.get() == first, "Tabs share the same stem buffer");
            near(first->sampleRate, 44100.0, 0.000001, "Cached sample rate");
            near(sharedTrack->getStem(Stem::vocals).getSampleRate(), 44100.0, 0.000001, "ProWav sample rate");
            require(sharedTrack->getStem(Stem::vocals).getFile() == source.getChildFile("vocals.wav"), "ProWav file path");
            std::weak_ptr<const StemAudioCache::Audio> evicted{first};
            auto bass{cache.load(sharedTrack, Stem::bass)};
            require(cache.load(sharedTrack, Stem::vocals) == first, "Evicted buffers remain shared while in use");
            first.reset();
            require(evicted.expired(), "Unused evicted samples are freed");
            sharedTrack.reset();
            require(bass->owner && bass->samples.getNumSamples() == 44100, "Readers retain Track lifetime");
            mustThrow([&] { cache.load({}, Stem::bass); }, "Reject missing Track");
        }
        {
            juce::AudioBuffer<float> stereo{2, 44100};
            stereo.clear();
            for (int i{}; i < stereo.getNumSamples(); ++i)
                stereo.setSample(1, i, 0.4f * std::sin(2.0 * juce::MathConstants<double>::pi * 1000.0 * i / 44100.0));
            SpectrumAnalyzer analyzer;
            const auto spectrum{analyzer.analyze(stereo)};
            const auto bin{static_cast<int>(std::max_element(spectrum.begin(), spectrum.end()) - spectrum.begin())};
            near(SpectrumAnalyzer::binToFrequency(bin, 44100), 1000.0, 12.0, "Right-channel stem appears in spectrum");
            require(spectrum[bin] > -30.0f, "Right-channel signal is not treated as silence");
            require(analyzer.analyze(stereo, [] { return true; }).empty(), "Stale spectrum analysis cancels");
            const auto converted{Resampler::resample(stereo, 44100.0, 48000.0, [] { return false; })};
            const auto convertedSpec{analyzer.analyze(*converted)};
            const auto convertedBin{static_cast<int>(std::max_element(convertedSpec.begin(), convertedSpec.end()) - convertedSpec.begin())};
            near(SpectrumAnalyzer::binToFrequency(convertedBin, 48000), 1000.0, 12.0, "Sample-rate conversion preserves frequency");
        }
        {
            juce::AudioBuffer<float> recording{1, 176400};
            for (int i{}; i < recording.getNumSamples(); ++i)
                recording.setSample(0, i, 0.2f * std::sin(2.0 * juce::MathConstants<double>::pi * 1000.0 * i / 44100.0));
            ProWav measured{recording, recording.getNumSamples(), 44100.0};
            require(measured.isAnalyzed(), "Merged recording constructor analyzes audio");
            near(measured.getSampleRate(), 44100.0, 0.000001, "Recording metadata preserves sample rate");
            require(measured.getFile() == juce::File{}, "Recording measurements have no backing file");
            require(!measured.getShortTermLoudness().empty() && std::isfinite(measured.getLoudnessRange()),
                    "Merged short-term loudness and LRA are available");
            require(getBandSetFor(Track::getStemName(Stem::hiHat)).source == "Hi-Hat",
                    "Shared stem names select Cade's hi-hat bands");
            require(getBandSetFor(Track::getStemName(Stem::fullMix)).source == "Full Mix",
                    "Shared stem names select Cade's full-mix bands");
        }
        near(mix.getRelativeLoudnessDb(Stem::vocals, Stem::bass), 6.0206, 0.002, "Vocal/bass ratio");
        near(mix.getStemToMixRatioDb(Stem::vocals), -6.0206, 0.002, "Stem/mix ratio");
        near(mix.getEnergyShare(Stem::vocals), 64.0, 0.01, "Vocal share");
        double total{};
        for (Stem stem : {Stem::vocals, Stem::bass, Stem::other, Stem::drums})
            total += mix.getEnergyShare(stem);
        near(total, 100.0, 0.001, "Main shares sum to 100");
        total = 0.0;
        for (Stem stem : {Stem::crash, Stem::hiHat, Stem::kick, Stem::ride, Stem::snare, Stem::toms})
            total += mix.getEnergyShare(stem);
        near(total, 100.0, 0.001, "Drum shares sum to 100");
        const auto ranking{mix.getLoudnessRanking()};
        require(ranking.front().stem == Stem::vocals && ranking.back().stem == Stem::other, "LUFS ranking");
        require(ranking[1].stem == Stem::bass && ranking[2].stem == Stem::drums, "Stable equal-level ordering");
        for (bool drums : {false, true})
            for (const auto& delta : mix.getStemDeltas(ref, drums))
            {
                require(delta.rmsDb.has_value(), "Non-silent delta is defined");
                near(*delta.rmsDb, 6.0206, 0.002, "Per-stem delta sign and magnitude");
            }

        const juce::File monoFile{fixtures.getChildFile("mono.wav")};
        writeTone(monoFile, 0.4f, 1);
        ProWav mono{monoFile};
        near(mono.getMeanSquarePower(), 0.08, 0.00001, "Mono power");
        const auto& history{mono.getMomentaryLoudness()};
        require(history.size() == 7, "One-second history has seven full-window readings");
        for (std::size_t i{}; i < history.size(); ++i)
        {
            near(history[i].timeSeconds, 0.4 + 0.1 * i, 0.00001, "Momentary timestamps");
            near(history[i].lufs, mono.getIntegratedLUFS(), 0.03, "Steady-tone momentary loudness");
            near(mix.getStem(Stem::vocals).getMomentaryLoudness()[i].lufs - history[i].lufs,
                 3.0103, 0.01, "Stereo versus mono momentary loudness");
        }
        near(mix.getStem(Stem::vocals).getMomentaryLoudness().back().lufs
                 - ref.getStem(Stem::vocals).getMomentaryLoudness().back().lufs,
             6.0206, 0.002, "Momentary gain difference");

        const juce::File shortFile{fixtures.getChildFile("short.wav")};
        writeTone(shortFile, 0.2f, 1, 13230);
        require(ProWav{shortFile}.getMomentaryLoudness().empty(), "Short clips have no full momentary window");
        writeTone(shortFile, 0.2f, 1, 17640);
        require(ProWav{shortFile}.getMomentaryLoudness().size() == 1, "Exactly 400 ms gives one reading");
        writeTone(shortFile, 0.2f, 1, 45423);
        ProWav partial{shortFile};
        require(partial.getMomentaryLoudness().size() == 8, "Final partial step is measured");
        near(partial.getMomentaryLoudness().back().timeSeconds, 1.03, 0.00001, "Final timestamp");
        writeTone(shortFile, 0.4f, 1, 88200, 0.2f);
        ProWav changing{shortFile};
        near(changing.getMomentaryLoudness().front().lufs
                 - changing.getMomentaryLoudness().back().lufs,
             6.0206, 0.03, "Momentary history follows changing loudness");
        require(std::isfinite(mono.getTruePeakDbTP()), "Mono true peak is finite");
        require(mono.getTruePeakDbTP() >= mono.getPeakDbFS() - 0.0001, "True peak includes sample peak");
        near(mono.getTruePeakDbTP(), mix.getStem(Stem::vocals).getTruePeakDbTP(),
             0.001, "Matching mono/stereo true peaks");
        near(mix.getStem(Stem::vocals).getTruePeakDbTP()
                 - ref.getStem(Stem::vocals).getTruePeakDbTP(),
             6.0206, 0.002, "True peak gain difference");
        near(mix.getRatioDb(mono, mix.getStem(Stem::vocals)), 0.0, 0.002, "Mono/stereo channel-averaged RMS");
        ProWav empty{};
        mustThrow([&] { mix.getRatioDb(empty, mono); }, "Empty ProWav must be rejected");

        writeTone(reference.getChildFile("other.wav"), 0.0f);
        Track partlySilent{reference.getChildFile("mix.wav"), reference};
        for (const auto& measurement : partlySilent.getStem(Stem::other).getMomentaryLoudness())
            require(measurement.lufs == -std::numeric_limits<double>::infinity(), "Silent momentary LUFS");
        require(partlySilent.getStem(Stem::other).getTruePeakDbTP()
                    == -std::numeric_limits<double>::infinity(), "Silent true peak");
        near(partlySilent.getEnergyShare(Stem::other), 0.0, 0.001, "Silent stem share");
        require(partlySilent.getLoudnessRanking().back().stem == Stem::other, "Silent stem ranks last");
        require(!mix.getStemDeltas(partlySilent)[2].rmsDb.has_value(), "Silent delta is undefined");
        mustThrow([&] { mix.getRatioDb(partlySilent.getStem(Stem::other), mono); }, "Silent ratio rejected");
        mustThrow([&] { mix.getEnergyShare(Stem::fullMix); }, "Full mix is not a stem");

        writeTrack(reference, 0.0f);
        Track silent{reference.getChildFile("mix.wav"), reference};
        mustThrow([&] { silent.getEnergyShare(Stem::vocals); }, "Zero energy total rejected");
        writeTone(reference.getChildFile("vocals.wav"), 0.1f, 2, 22050);
        mustThrow([&] { Track mismatch{reference.getChildFile("mix.wav"), reference}; }, "Mismatched durations rejected");
        std::cout << "PASS: shared stem cache, stereo spectrum, resampling, ratios, shares, ranking, deltas and invalid inputs\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
