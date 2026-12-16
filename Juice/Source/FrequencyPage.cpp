//
// Created by Cade McBeth on 2026-11-11.
//
#include "FrequencyPage.h"
#include "PluginProcessor.h"
#include "Resampler.h"
#include <algorithm>
#include <cmath>

namespace
{
    constexpr float minFreqHz = 20.0f;
    constexpr float maxFreqHz = 20000.0f;
    constexpr float minDb     = -90.0f;
    constexpr float maxDb     = 0.0f;
    constexpr float maxDiffDb = 12.0f;   // +/- range for the band comparison bars

    float freqToX (float freqHz, juce::Rectangle<float> area)
    {
        const float clamped = std::clamp (freqHz, minFreqHz, maxFreqHz);
        const float norm = (std::log10 (clamped) - std::log10 (minFreqHz))
                         / (std::log10 (maxFreqHz) - std::log10 (minFreqHz));
        return area.getX() + norm * area.getWidth();
    }

    float dbToY (float db, juce::Rectangle<float> area)
    {
        const float clamped = std::clamp (db, minDb, maxDb);
        const float norm = (clamped - minDb) / (maxDb - minDb);
        return area.getBottom() - norm * area.getHeight();
    }
}

FrequencyPage::FrequencyPage (JuiceAudioProcessor& p)
    : processor (p)
{
    title.setText ("Frequency", juce::dontSendNotification);
    title.setFont (juce::FontOptions (24.0f));
    // title
    addAndMakeVisible (title);

    // engage analysis button
    analyzeButton.onClick = [this] { runAnalysis(); };
    addAndMakeVisible (analyzeButton);
    for (int i{}; i <= static_cast<int>(Track::Stem::toms); ++i)
        stemSelector.addItem(Track::getStemName(static_cast<Track::Stem>(i)), i + 1);
    stemSelector.setSelectedId(1, juce::dontSendNotification);
    stemSelector.onChange = [this] { runAnalysis(true); };
    addAndMakeVisible(stemSelector);
    comparisonSelector.addItem("Analyzed user mix", 1);
    comparisonSelector.addItem("Recording (full mix)", 2);
    comparisonSelector.setSelectedId(1, juce::dontSendNotification);
    comparisonSelector.onChange = [this] { runAnalysis(); };
    addAndMakeVisible(comparisonSelector);
    statusMessage = "Choose a stem and click Analyze. Separate tracks on Input / Loudness first.";
    startTimerHz(5);
}

FrequencyPage::~FrequencyPage()
{
    stopTimer();
    ++generation;
    analysisPool.removeAllJobs(true, -1);
}

void FrequencyPage::invalidateAnalysis(bool preserveRecording)
{
    ++generation;
    pending = false;
    hasAnalysis = false;
    if (!preserveRecording) userSpec.clear();
    refSpec.clear();
    bandResults.clear();
    const juce::ScopedLock guard{resultLock};
    completed.reset();
}

void FrequencyPage::timerCallback()
{
    const auto ref{processor.getTrackAnalysis().get(TrackAnalysis::Source::reference)};
    const auto mix{processor.getTrackAnalysis().get(TrackAnalysis::Source::mix)};
    const auto input{processor.getReferenceTrack()};
    if (referenceRevision != ref.revision || mixRevision != mix.revision || inputRevision != input.revision)
    {
        const bool refresh{pending || hasAnalysis};
        referenceRevision = ref.revision;
        mixRevision = mix.revision;
        inputRevision = input.revision;
        invalidateAnalysis();
        statusMessage = "Track changed. Choose a stem and click Analyze.";
        if (refresh) runAnalysis();
        repaint();
    }
    std::optional<Result> result;
    {
        const juce::ScopedLock guard{resultLock};
        result.swap(completed);
    }
    if (!result || result->generation != generation.load()) return;
    pending = false;
    statusMessage = result->error;
    if (result->error.isEmpty())
    {
        refSpec = std::move(result->reference);
        userSpec = std::move(result->mix);
        analyzedSampleRate = result->sampleRate;
        hasAnalysis = true;
        if (!userSpec.empty()) bandResults = compareBands(userSpec, refSpec, currentStem, analyzedSampleRate);
    }
    repaint();
}

void FrequencyPage::resized()
{
    auto area = getLocalBounds().reduced (16);

    auto header = area.removeFromTop (36);
    analyzeButton.setBounds (header.removeFromRight (100));
    header.removeFromRight (12);
    title.setBounds (header);

    area.removeFromTop (12);

    auto controls = area.removeFromTop(28);
    stemSelector.setBounds(controls.removeFromLeft(160));
    controls.removeFromLeft(12);
    comparisonSelector.setBounds(controls.removeFromLeft(210));
    area.removeFromTop(12);

    plotBounds  = area.removeFromTop (static_cast<int> (area.getHeight() * 0.60f));
    area.removeFromTop (12);
    bandsBounds = area;
}

void FrequencyPage::runAnalysis(bool preserveRecording)
{
    const bool recording{comparisonSelector.getSelectedId() == 2};
    // A reference-stem change does not change the recorded comparison source.
    // Keep its curve (and existing frequency grid) while the new result loads.
    invalidateAnalysis(preserveRecording && recording
        && processor.getState().getRawParameterValue("record")->load() <= 0.5f
        && processor.getRecordedLength() >= SpectrumAnalyzer::fftSize);
    const auto stem{static_cast<Track::Stem>(stemSelector.getSelectedId() - 1)};
    currentStem = Track::getStemName(stem);
    const auto reference{processor.getTrackAnalysis().get(TrackAnalysis::Source::reference)};
    const auto mix{processor.getTrackAnalysis().get(TrackAnalysis::Source::mix)};
    const auto input{processor.getReferenceTrack()};
    referenceRevision = reference.revision;
    mixRevision = mix.revision;
    inputRevision = input.revision;

    std::shared_ptr<const juce::AudioBuffer<float>> recordingAudio;
    const double recordingRate{processor.getRecordingSampleRate()};
    if (recording)
    {
        if (processor.getState().getRawParameterValue("record")->load() > 0.5f)
            statusMessage = "Stop recording before analyzing it.";
        else if (processor.getRecordedLength() < SpectrumAnalyzer::fftSize)
            statusMessage = "Record at least 0.1 seconds, then click Analyze.";
        else
        {
            const auto& source{processor.getRecordingBuffer()};
            const int count{std::min(processor.getRecordedLength(), source.getNumSamples())};
            auto copy{std::make_shared<juce::AudioBuffer<float>>(source.getNumChannels(), count)};
            for (int ch{}; ch < source.getNumChannels(); ++ch) copy->copyFrom(ch, 0, source, ch, 0, count);
            recordingAudio = std::move(copy);
        }
        if (!recordingAudio) { repaint(); return; }
    }
    if (!reference.track && (stem != Track::Stem::fullMix || !input.original))
    {
        statusMessage = "Separate the reference on Input / Loudness before analyzing this stem.";
        repaint();
        return;
    }
    pending = true;
    statusMessage = "Loading stem and analyzing frequencies...";
    const int request{generation.load()};
    analysisPool.addJob([this, request, stem, reference, mix, input, recordingAudio, recordingRate, recording]
    {
        const auto cancelled = [this, request] { return generation.load() != request; };
        Result result;
        result.generation = request;
        try
        {
            if (cancelled()) return;
            std::shared_ptr<const StemAudioCache::Audio> refStem, mixStem;
            auto refAudio{input.original};
            double rate{input.originalSampleRate};
            if (reference.track)
            {
                refStem = processor.getStemAudioCache().load(reference.track, stem);
                refAudio = std::shared_ptr<const juce::AudioBuffer<float>>{refStem, &refStem->samples};
                rate = refStem->sampleRate;
            }
            if (cancelled()) return;
            auto userAudio{recordingAudio};
            double userRate{recordingRate};
            if (!recording && mix.track)
            {
                mixStem = processor.getStemAudioCache().load(mix.track, stem);
                userAudio = std::shared_ptr<const juce::AudioBuffer<float>>{mixStem, &mixStem->samples};
                userRate = mixStem->sampleRate;
            }
            if (cancelled()) return;
            if (!refAudio || refAudio->getNumSamples() < SpectrumAnalyzer::fftSize)
                throw std::runtime_error("Reference audio is too short for frequency analysis");
            // Compare on one frequency grid; downsample to the lower rate.
            const double commonRate{userAudio ? std::min(rate, userRate) : rate};
            if (!juce::approximatelyEqual(rate, commonRate))
                refAudio = Resampler::resample(*refAudio, rate, commonRate, cancelled);
            if (userAudio && !juce::approximatelyEqual(userRate, commonRate))
                userAudio = Resampler::resample(*userAudio, userRate, commonRate, cancelled);
            if (cancelled()) return;
            if (!refAudio || refAudio->getNumSamples() < SpectrumAnalyzer::fftSize
                || (userAudio && userAudio->getNumSamples() < SpectrumAnalyzer::fftSize))
                throw std::runtime_error("Audio is too short at the comparison sample rate");
            SpectrumAnalyzer analyzer;
            result.reference = analyzer.analyze(*refAudio, cancelled);
            if (cancelled()) return;
            if (userAudio) result.mix = analyzer.analyze(*userAudio, cancelled);
            result.sampleRate = commonRate;
        }
        catch (const std::exception& error) { result.error = error.what(); }
        const juce::ScopedLock guard{resultLock};
        if (!cancelled()) completed = std::move(result);
    });
    repaint();
}

void FrequencyPage::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff2b2b2b));

    drawSpectrumPlot (g, plotBounds);
    drawBandComparison (g, bandsBounds);
}

void FrequencyPage::drawSpectrumPlot (juce::Graphics& g, juce::Rectangle<int> bounds)
{
    auto area = bounds.toFloat();
    g.setColour (juce::Colour (0xff1e1e1e));
    g.fillRoundedRectangle (area, 6.0f);
    g.setColour (juce::Colour (0xff444444));
    g.drawRoundedRectangle (area, 6.0f, 1.0f);

    auto plot = area.reduced (36.0f, 20.0f);
    plot.removeFromBottom (8.0f); // room for Hz labels

    // Frequency grid lines
    const std::pair<float, const char*> freqMarkers[] = {
        { 50.0f, "50" }, { 100.0f, "100" }, { 200.0f, "200" },
        { 500.0f, "500" }, { 1000.0f, "1k" }, { 2000.0f, "2k" },
        { 5000.0f, "5k" }, { 10000.0f, "10k" }, { 20000.0f, "20k" }
    };

    g.setFont (juce::FontOptions (11.0f));
    for (const auto& [freq, label] : freqMarkers)
    {
        const float x = freqToX (freq, plot);
        g.setColour (juce::Colour (0xff303030));
        g.drawVerticalLine (static_cast<int> (x), plot.getY(), plot.getBottom());

        g.setColour (juce::Colours::grey);
        g.drawText (label, static_cast<int> (x - 16), static_cast<int> (plot.getBottom() + 2),
                    32, 14, juce::Justification::centred);
    }

    // dB grid lines
    for (int db = -80; db <= 0; db += 20)
    {
        const float y = dbToY (static_cast<float> (db), plot);
        g.setColour (juce::Colour (0xff303030));
        g.drawHorizontalLine (static_cast<int> (y), plot.getX(), plot.getRight());

        g.setColour (juce::Colours::grey);
        g.drawText (juce::String (db), static_cast<int> (area.getX() + 4), static_cast<int> (y - 7),
                    28, 14, juce::Justification::centredRight);
    }

    if (! hasAnalysis)
    {
        g.setColour (juce::Colours::lightgrey);
        g.setFont (juce::FontOptions (14.0f));
        g.drawText (statusMessage, bounds, juce::Justification::centred);
        if (userSpec.empty()) return;
    }

    // Subtle band dividers for the selected instrument
    const auto& bandSet = getBandSetFor (currentStem);
    g.setColour (juce::Colour (0x22ffffff));
    for (const auto& b : bandSet.bands)
    {
        const float x = freqToX (b.lowHz, plot);
        g.drawVerticalLine (static_cast<int> (x), plot.getY(), plot.getBottom());
    }

    auto buildPath = [&] (const std::vector<float>& spec)
    {
        juce::Path path;
        bool started = false;

        for (int bin = 1; bin < static_cast<int> (spec.size()); ++bin)
        {
            const float freq = SpectrumAnalyzer::binToFrequency (bin, analyzedSampleRate);
            if (freq < minFreqHz || freq > maxFreqHz)
                continue;

            const float x = freqToX (freq, plot);
            const float y = dbToY (spec[bin], plot);

            if (! started)
            {
                path.startNewSubPath (x, y);
                started = true;
            }
            else
            {
                path.lineTo (x, y);
            }
        }
        return path;
    };

    // Draw reference first, then user on top (matching InputPage colors)
    g.setColour (juce::Colours::lightskyblue);
    g.strokePath (buildPath (refSpec), juce::PathStrokeType (1.8f));

    g.setColour (juce::Colours::orange);
    g.strokePath (buildPath (userSpec), juce::PathStrokeType (1.8f));

    // Legend (top-right)
    auto legend = plot.removeFromTop (18.0f).removeFromRight (160.0f);
    g.setFont (juce::FontOptions (12.0f));

    g.setColour (juce::Colours::orange);
    g.drawText ("User", legend.removeFromLeft (60.0f), juce::Justification::centredRight);
    legend.removeFromLeft (10.0f);
    g.setColour (juce::Colours::lightskyblue);
    g.drawText ("Reference", legend, juce::Justification::centredRight);
}

void FrequencyPage::drawBandComparison (juce::Graphics& g, juce::Rectangle<int> bounds)
{
    auto area = bounds.toFloat();
    g.setColour (juce::Colour (0xff1e1e1e));
    g.fillRoundedRectangle (area, 6.0f);
    g.setColour (juce::Colour (0xff444444));
    g.drawRoundedRectangle (area, 6.0f, 1.0f);

    if (! hasAnalysis || bandResults.empty())
    {
        g.setColour (juce::Colours::grey);
        g.setFont (juce::FontOptions (13.0f));
        g.drawText (hasAnalysis ? "Reference only: analyze a user mix on Loudness to compare matching stems."
                               : "Band comparison (" + currentStem + ") will appear here.",
                    bounds, juce::Justification::centred);
        return;
    }

    auto inner = bounds.reduced (12, 8);
    const int rowHeight = inner.getHeight() / static_cast<int> (bandResults.size());

    for (const auto& r : bandResults)
    {
        auto row = inner.removeFromTop (rowHeight);
        auto nameArea = row.removeFromLeft (110);
        auto valArea  = row.removeFromRight (75);
        auto barArea  = row.reduced (8, 4);

        const bool notableDiff = std::abs (r.diffDb) >= 3.0f;

        // Band name
        g.setFont (juce::FontOptions (13.0f));
        g.setColour (notableDiff ? juce::Colours::white : juce::Colours::lightgrey);
        g.drawText (r.name, nameArea, juce::Justification::centredLeft);

        // Center-zero differential bar
        const float midX = barArea.toFloat().getCentreX();
        const float halfW = barArea.getWidth() * 0.5f;
        const float norm = std::clamp (r.diffDb / maxDiffDb, -1.0f, 1.0f);

        g.setColour (juce::Colour (0xff383838));
        g.drawVerticalLine (static_cast<int> (midX),
                            static_cast<float> (barArea.getY()),
                            static_cast<float> (barArea.getBottom()));

        const float barW = std::abs (norm) * halfW;
        const float barX = (norm >= 0.0f) ? midX : (midX - barW);

        g.setColour (norm >= 0.0f ? juce::Colours::orange : juce::Colours::lightskyblue);
        g.fillRoundedRectangle (barX, static_cast<float> (barArea.getY() + 2),
                                std::max (barW, 2.0f), static_cast<float> (barArea.getHeight() - 4), 2.0f);

        // Numeric dB difference
        const juce::String sign = (r.diffDb > 0.0f) ? "+" : "";
        g.setColour (notableDiff ? (r.diffDb > 0.0f ? juce::Colours::orange : juce::Colours::lightskyblue)
                                 : juce::Colours::lightgrey);
        g.drawText (sign + juce::String (r.diffDb, 1) + " dB", valArea, juce::Justification::centredRight);
    }
}
