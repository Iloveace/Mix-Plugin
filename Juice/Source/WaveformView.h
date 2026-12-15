//
// Waveform display used to check the audio that is inside the plugin.
// Header-only on purpose, so no build-file changes are needed.
//
// The view doesn't know where its audio comes from. It is given a "provider" function that
// returns a Snapshot of what to draw, and a Timer asks for a fresh snapshot 30 times a second,
// repainting only when something changed. Two providers are at the bottom of this file:
//   makeRecordingProvider  - the buffer we record DAW audio into (grows while recording)
//   makeReferenceProvider  - the reference track loaded from a file
//
#pragma once
#include <JuceHeader.h>
#include <functional>
#include <memory>
#include <vector>
#include "PluginProcessor.h"

class WaveformView : public juce::Component,
                     private juce::Timer
{
public:
    struct Snapshot
    {
        // If the audio is owned by a shared_ptr, put it here so it can't be freed mid-paint.
        std::shared_ptr<const juce::AudioBuffer<float>> keepAlive;

        const juce::AudioBuffer<float>* audio = nullptr;  // nullptr = nothing to draw
        int    validSamples = 0;     // how much of `audio` holds real data (the rest is drawn as empty)
        double sampleRate   = 0.0;
        int    revision     = 0;     // change this to force a repaint when the audio itself is replaced

        juce::String caption;        // optional second line of text
        juce::String emptyText;      // shown instead of a waveform when there is nothing to draw (optional)
    };

    using Provider = std::function<Snapshot()>;

    WaveformView (Provider p, juce::Colour waveformColour, juce::String defaultEmptyText)
        : provider (std::move (p)),
          colour (waveformColour),
          defaultEmpty (std::move (defaultEmptyText))
    {
        startTimerHz (30);
    }

    ~WaveformView() override { stopTimer(); }

    void paint (juce::Graphics& g) override
    {
        const Snapshot s = provider();
        auto bounds = getLocalBounds();
        g.fillAll (juce::Colour (0xff1e1e1e));

        const int capacity = s.audio != nullptr ? s.audio->getNumSamples() : 0;
        const int length   = juce::jmin (s.validSamples, capacity);

        auto wave = bounds.reduced (1);
        const int   w       = wave.getWidth();
        const float centreY = (float) wave.getCentreY();
        const float halfH   = (float) wave.getHeight() * 0.5f;

        // centre line
        g.setColour (juce::Colours::darkgrey);
        g.drawHorizontalLine ((int) centreY, (float) wave.getX(), (float) wave.getRight());

        float peak = 0.0f;

        if (s.audio != nullptr && length > 0 && w > 0)
        {
            updateColumns (s, capacity, length, w);
            const float samplesPerPixel = (float) capacity / (float) w;
            g.setColour (colour);

            for (int x = 0; x < w; ++x)
            {
                if ((int) ((float) x * samplesPerPixel) >= length)
                    break;                                   // not recorded yet

                const float lo = columns[(size_t) x].getStart();
                const float hi = columns[(size_t) x].getEnd();
                peak = juce::jmax (peak, juce::jmax (hi, -lo));

                const float top    = centreY - juce::jlimit (-1.0f, 1.0f, hi) * halfH;
                const float bottom = centreY - juce::jlimit (-1.0f, 1.0f, lo) * halfH;
                g.fillRect ((float) (wave.getX() + x), top, 1.0f, juce::jmax (1.0f, bottom - top));
            }
        }

        // status text
        juce::String text;
        if (s.audio == nullptr || length == 0 || s.sampleRate <= 0.0)
        {
            text = s.emptyText.isNotEmpty() ? s.emptyText : defaultEmpty;
        }
        else
        {
            const double validSeconds = (double) length   / s.sampleRate;
            const double totalSeconds = (double) capacity / s.sampleRate;

            text = (length >= capacity ? formatSeconds (totalSeconds)
                                       : formatSeconds (validSeconds) + " / " + formatSeconds (totalSeconds))
                 + "    Peak: "
                 + (peak > 0.0f ? juce::String (juce::Decibels::gainToDecibels (peak), 1) + " dBFS"
                                : juce::String ("-inf (silence)"));
        }

        auto textArea = bounds.reduced (6);
        g.setColour (juce::Colours::white);
        g.setFont (juce::FontOptions (14.0f));
        g.drawText (text, textArea.removeFromTop (18), juce::Justification::topLeft);

        if (s.caption.isNotEmpty())
        {
            g.setColour (juce::Colours::lightgrey);
            g.setFont (juce::FontOptions (12.0f));
            g.drawText (s.caption, textArea.removeFromTop (16), juce::Justification::topLeft);
        }

        g.setColour (juce::Colours::grey);
        g.drawRect (bounds);
    }

private:
    static juce::String formatSeconds (double seconds)
    {
        if (seconds < 60.0)
            return juce::String (seconds, 1) + " s";

        const int minutes = (int) (seconds / 60.0);
        return juce::String (minutes) + ":" + juce::String (seconds - 60.0 * minutes, 1).paddedLeft ('0', 4);
    }

    void timerCallback() override
    {
        const Snapshot s = provider();

        if (s.revision != lastRevision || s.validSamples != lastValid || s.audio != lastAudio)
        {
            lastRevision = s.revision;
            lastValid    = s.validSamples;
            lastAudio    = s.audio;
            repaint();
        }
    }

    // Min/max of each pixel column, cached so that a long recording (minutes of audio) isn't
    // rescanned on every repaint. While recording, only the newly recorded samples are scanned.
    // The cache starts over when the audio, its revision, the width or the buffer size changes,
    // or when the valid length shrinks (a new take started).
    void updateColumns (const Snapshot& s, int capacity, int length, int w)
    {
        if (s.audio != cachedAudio || s.revision != cachedRevision || w != cachedWidth
             || capacity != cachedCapacity || length < cachedLength)
        {
            columns.assign ((size_t) w, {});
            cachedAudio = s.audio;   cachedRevision = s.revision;
            cachedWidth = w;         cachedCapacity = capacity;
            cachedLength = 0;
        }

        if (length <= cachedLength)
            return;

        const float samplesPerPixel = (float) capacity / (float) w;
        // Start at the column holding the last scanned sample: it may have been only partly recorded.
        const int firstColumn = juce::jlimit (0, w - 1, (int) ((float) juce::jmax (0, cachedLength - 1) / samplesPerPixel));

        for (int x = firstColumn; x < w; ++x)
        {
            const int start = (int) ((float) x * samplesPerPixel);
            if (start >= length)
                break;

            const int end = juce::jmin (length, juce::jmax (start + 1, (int) ((float) (x + 1) * samplesPerPixel)));

            float lo = 0.0f, hi = 0.0f;
            for (int ch = 0; ch < s.audio->getNumChannels(); ++ch)
            {
                auto r = s.audio->findMinMax (ch, start, end - start);
                lo = juce::jmin (lo, r.getStart());
                hi = juce::jmax (hi, r.getEnd());
            }
            columns[(size_t) x] = { lo, hi };
        }

        cachedLength = length;
    }

    Provider provider;
    juce::Colour colour;
    juce::String defaultEmpty;

    std::vector<juce::Range<float>> columns;
    const juce::AudioBuffer<float>* cachedAudio = nullptr;
    int cachedRevision = -1, cachedWidth = -1, cachedCapacity = -1, cachedLength = 0;

    int lastRevision = -1;
    int lastValid    = -1;
    const juce::AudioBuffer<float>* lastAudio = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WaveformView)
};

//==============================================================================
// Provider: the buffer the DAW audio is recorded into.
inline WaveformView::Provider makeRecordingProvider (JuiceAudioProcessor& processor)
{
    return [proc = &processor]
    {
        WaveformView::Snapshot s;
        s.audio        = &proc->getRecordingBuffer();
        s.validSamples = proc->getRecordedLength();
        s.sampleRate   = proc->getRecordingSampleRate();
        return s;
    };
}

// Provider: the reference track loaded from a file.
inline WaveformView::Provider makeReferenceProvider (JuiceAudioProcessor& processor)
{
    return [proc = &processor]
    {
        using Status = JuiceAudioProcessor::ReferenceTrack::Status;

        const auto track = proc->getReferenceTrack();

        WaveformView::Snapshot s;
        s.revision = track.revision;

        switch (track.status)
        {
            case Status::loading:
                s.emptyText = "Loading " + track.fileName + " ...";
                break;

            case Status::failed:
                s.emptyText = track.fileName + ": " + track.message;
                break;

            case Status::ready:
            {
                s.keepAlive    = track.audio;
                s.audio        = track.audio.get();
                s.validSamples = track.audio->getNumSamples();
                s.sampleRate   = track.sampleRate;

                const juce::String rate = juce::approximatelyEqual (track.originalSampleRate, track.sampleRate)
                    ? juce::String (track.sampleRate / 1000.0, 1) + " kHz"
                    : juce::String (track.originalSampleRate / 1000.0, 1) + " kHz -> "
                        + juce::String (track.sampleRate / 1000.0, 1) + " kHz (resampled)";

                s.caption = track.fileName + "    " + rate;
                break;
            }

            case Status::empty:
                break;
        }

        return s;
    };
}
