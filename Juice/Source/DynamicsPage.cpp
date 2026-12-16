//
// Created by Cade McBeth on 2026-11-11.
// Dynamics comparison: Austin Goertz.
//
#include "DynamicsPage.h"
#include <cmath>

namespace
{
    const juce::Colour referenceColour { juce::Colours::lightskyblue };
    const juce::Colour mixColour       { juce::Colours::orange };

    juce::String number (double value)
    {
        if (std::isnan (value))      return "n/a";
        if (! std::isfinite (value)) return value < 0 ? "-inf" : "+inf";
        return juce::String (value, 1);
    }

    juce::String difference (double mixValue, double referenceValue)
    {
        if (! std::isfinite (mixValue) || ! std::isfinite (referenceValue))
            return "n/a";
        const double d = mixValue - referenceValue;
        return (d > 0 ? "+" : "") + juce::String (d, 1);
    }

    juce::String statusText (const TrackAnalysis::Snapshot& snapshot)
    {
        if (snapshot.status == TrackAnalysis::Status::empty)
            return "Not analyzed";
        return snapshot.fileName + ": " + snapshot.message;
    }

    juce::String statusText (const JuiceAudioProcessor::RecordingAnalysis& analysis)
    {
        if (analysis.status == JuiceAudioProcessor::RecordingAnalysis::Status::empty)
            return "Not analyzed";
        return analysis.message;
    }
}

//==============================================================================
DynamicsPage::DynamicsPage (JuiceAudioProcessor& p) : processor (p)
{
    // Analyze both: the reference (stem separation, only if not done yet) and the recording
    analyzeButton.onClick = [this]
    {
        const auto problems = processor.analyzeReferenceAndRecording();
        if (problems.isNotEmpty())
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Analyze", problems);
    };

    // Stem selector: same list and order as the Loudness tab (item id = enum value + 1)
    int id = 1;
    for (auto stem : { Track::Stem::fullMix, Track::Stem::vocals, Track::Stem::bass, Track::Stem::other,
                       Track::Stem::drums, Track::Stem::crash, Track::Stem::hiHat, Track::Stem::kick,
                       Track::Stem::ride, Track::Stem::snare, Track::Stem::toms })
        stemSelector.addItem (Track::getStemName (stem), id++);
    stemSelector.setSelectedId (1, juce::dontSendNotification);      // Full mix

    graphSelector.addItem ("Short-term loudness + LRA band (macro)", shortTermGraph);
    graphSelector.addItem ("PSR over time (micro)", psrGraph);
    graphSelector.setSelectedId (shortTermGraph, juce::dontSendNotification);

    // Changing a selector only marks the page for a redraw on the next timer tick
    stemSelector.onChange = graphSelector.onChange = [this] { dirty = true; };

    stemLabel.setText ("Stem", juce::dontSendNotification);
    graphLabel.setText ("Graph", juce::dontSendNotification);

    report.setMultiLine (true);
    report.setReadOnly (true);
    report.setScrollbarsShown (true);
    report.setFont (juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 13.0f, juce::Font::plain)));

    for (auto* c : { static_cast<juce::Component*> (&analyzeButton),
                     static_cast<juce::Component*> (&stemLabel), static_cast<juce::Component*> (&stemSelector),
                     static_cast<juce::Component*> (&graphLabel), static_cast<juce::Component*> (&graphSelector),
                     static_cast<juce::Component*> (&report) })
        addAndMakeVisible (c);

    startTimerHz (5);
    timerCallback();
}

DynamicsPage::~DynamicsPage()
{
    stopTimer();
}

//==============================================================================
// Message thread, 5 times a second. Picks up new analysis results by revision number.
void DynamicsPage::timerCallback()
{
    auto newReference = processor.getTrackAnalysis().get (TrackAnalysis::Source::reference);
    auto newRecording = processor.getRecordingAnalysis();

    const bool recordingNow = processor.getState().getRawParameterValue ("record")->load() > 0.5f;
    analyzeButton.setEnabled (! recordingNow
                              && newRecording.status != JuiceAudioProcessor::RecordingAnalysis::Status::running);

    if (newReference.revision != referenceRevision || newRecording.revision != recordingRevision)
    {
        referenceRevision = newReference.revision;
        recordingRevision = newRecording.revision;
        reference = std::move (newReference);
        recording = std::move (newRecording);
        dirty = true;
    }

    if (dirty)
    {
        dirty = false;
        refresh();
        repaint();
    }
}

Track::Stem DynamicsPage::getSelectedStem() const
{
    return static_cast<Track::Stem> (stemSelector.getSelectedId() - 1);
}

// The selected stem of the analysed reference, or nullptr if the reference isn't analysed yet.
const ProWav* DynamicsPage::getReferenceStem() const
{
    return reference.track != nullptr ? &reference.track->getStem (getSelectedStem()) : nullptr;
}

// The analysed recording (always as recorded, never separated), or nullptr.
const ProWav* DynamicsPage::getRecording() const
{
    return recording.audio.get();
}

//==============================================================================
void DynamicsPage::refresh()
{
    const auto stemName = Track::getStemName (getSelectedStem());
    const ProWav* refAudio = getReferenceStem();
    const ProWav* mixAudio = getRecording();

    const auto ref  = refAudio != nullptr ? DynamicsMetrics::summarise (*refAudio) : DynamicsMetrics::Summary{};
    const auto user = mixAudio != nullptr ? DynamicsMetrics::summarise (*mixAudio) : DynamicsMetrics::Summary{};

    juce::String text;
    text << "Reference: " << statusText (reference) << "\n"
         << "Recording: " << statusText (recording) << "\n";

    if (refAudio == nullptr || mixAudio == nullptr)
        text << "\nLoad a reference and record on the Input tab, then click Analyze. The recording is\n"
                "compared, as it is, with the selected stem of the reference.\n";

    text << "\nRecording vs reference " << stemName << "\n";

    // Verdict first: it's what the user wants to read without scrolling
    if (refAudio != nullptr && mixAudio != nullptr)
        for (const auto& line : DynamicsMetrics::compare (ref, user, stemName))
            text << "- " << line << "\n";

    text << "\nMeasurement               Reference   Recording   Rec - ref\n";

    const auto row = [&] (const juce::String& name, double refValue, double mixValue)
    {
        text << name.paddedRight (' ', 26)
             << number (refValue).paddedRight (' ', 12)
             << number (mixValue).paddedRight (' ', 12)
             << difference (mixValue, refValue) << "\n";
    };

    row ("Micro  PLR (dB)",           ref.plrDb,          user.plrDb);
    row ("       Crest factor (dB)",  ref.crestFactorDb,  user.crestFactorDb);
    row ("       PSR median (dB)",    ref.psrMedianDb,    user.psrMedianDb);
    row ("       PSR min (dB)",       ref.psrMinDb,       user.psrMinDb);
    row ("Macro  LRA (LU)",           ref.lraLU,          user.lraLU);
    row ("Level  Integrated (LUFS)",  ref.integratedLUFS, user.integratedLUFS);
    row ("       True peak (dBTP)",   ref.truePeakDbTP,   user.truePeakDbTP);

    report.setText (text, false);
    report.setCaretPosition (0);    // keep the status lines at the top in view
}

//==============================================================================
void DynamicsPage::drawGraph (juce::Graphics& g) const
{
    const bool psr = graphSelector.getSelectedId() == psrGraph;

    // Fixed scales so the two tracks (and screenshots) are always comparable
    const double yMin = psr ? 0.0 : -60.0;
    const double yMax = psr ? 24.0 : 0.0;
    const double yStep = psr ? 6.0 : 10.0;

    g.setColour (juce::Colour (0xff181818));
    g.fillRect (graphBounds);

    auto plot = graphBounds.reduced (4).withTrimmedLeft (34).withTrimmedTop (18).withTrimmedBottom (14).toFloat();

    double duration = 0.0;
    for (const auto* audio : { getReferenceStem(), getRecording() })
        if (audio != nullptr)
            duration = std::max (duration, audio->getDurationSeconds());

    const auto xFor = [&] (double t) { return plot.getX() + (float) (t / juce::jmax (0.001, duration)) * plot.getWidth(); };
    const auto yFor = [&] (double v)
    {
        return plot.getBottom() - (float) juce::jlimit (0.0, 1.0, (v - yMin) / (yMax - yMin)) * plot.getHeight();
    };

    // Grid and value labels
    g.setFont (juce::FontOptions (11.0f));
    for (double v = yMin; v <= yMax + 0.001; v += yStep)
    {
        g.setColour (juce::Colour (0xff333333));
        g.drawHorizontalLine ((int) yFor (v), plot.getX(), plot.getRight());
        g.setColour (juce::Colours::grey);
        g.drawText (juce::String ((int) v), juce::Rectangle<float> ((float) graphBounds.getX() + 2.0f, yFor (v) - 7.0f, 30.0f, 14.0f),
                    juce::Justification::centredRight);
    }

    // Time labels
    g.drawText ("0 s", juce::Rectangle<float> (plot.getX(), plot.getBottom() + 1.0f, 60.0f, 13.0f), juce::Justification::left);
    g.drawText (juce::String (duration, 1) + " s", juce::Rectangle<float> (plot.getRight() - 60.0f, plot.getBottom() + 1.0f, 60.0f, 13.0f),
                juce::Justification::right);

    // LRA bands: the 10th-95th percentile range LRA measures, one per track
    if (! psr)
    {
        for (const auto& [audio, colour] : { std::pair { getReferenceStem(), referenceColour },
                                             std::pair { getRecording(), mixColour } })
            if (audio != nullptr)
            {
                const auto s = DynamicsMetrics::summarise (*audio);
                if (std::isfinite (s.lraLowLUFS) && std::isfinite (s.lraHighLUFS))
                {
                    const float top = yFor (s.lraHighLUFS), bottom = yFor (s.lraLowLUFS);
                    g.setColour (colour.withAlpha (0.15f));
                    g.fillRect (juce::Rectangle<float> (plot.getX(), top, plot.getWidth(), juce::jmax (1.0f, bottom - top)));
                    g.setColour (colour.withAlpha (0.5f));
                    g.drawHorizontalLine ((int) top, plot.getX(), plot.getRight());
                    g.drawHorizontalLine ((int) bottom, plot.getX(), plot.getRight());
                }
            }
    }

    // Curves
    for (const auto& [audio, colour] : { std::pair { getReferenceStem(), referenceColour },
                                         std::pair { getRecording(), mixColour } })
    {
        if (audio == nullptr)
            continue;

        juce::Path path;
        bool started = false;
        const auto addPoint = [&] (double t, double v)
        {
            if (! std::isfinite (v)) { started = false; return; }      // gap for silence
            if (! started) path.startNewSubPath (xFor (t), yFor (v));
            else           path.lineTo (xFor (t), yFor (v));
            started = true;
        };

        if (psr)
            for (const auto& r : DynamicsMetrics::psrHistory (*audio))
                addPoint (r.timeSeconds, r.psrDb);
        else
            for (const auto& r : audio->getShortTermLoudness())
                addPoint (r.timeSeconds, r.lufs > -70.0 ? r.lufs : std::numeric_limits<double>::quiet_NaN());

        g.setColour (colour);
        g.strokePath (path, juce::PathStrokeType (1.5f));
    }

    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (13.0f));
    g.drawText (psr ? "PSR (dB): lower = more squashed.  Blue reference stem / orange recording"
                    : "Short-term loudness (LUFS), shaded band = LRA.  Blue reference stem / orange recording",
                graphBounds.reduced (6, 3).removeFromTop (16), juce::Justification::topLeft);
}

void DynamicsPage::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff2b2b2b));
    drawGraph (g);
}

void DynamicsPage::resized()
{
    auto area = getLocalBounds().reduced (12);

    auto selectors = area.removeFromTop (32);
    analyzeButton.setBounds (selectors.removeFromLeft (100).reduced (2));
    selectors.removeFromLeft (12);
    stemLabel.setBounds (selectors.removeFromLeft (42));
    stemSelector.setBounds (selectors.removeFromLeft (150).reduced (2));
    selectors.removeFromLeft (16);
    graphLabel.setBounds (selectors.removeFromLeft (48));
    graphSelector.setBounds (selectors.removeFromLeft (290).reduced (2));

    area.removeFromTop (4);
    graphBounds = area.removeFromBottom (juce::jmax (150, area.getHeight() / 2));
    area.removeFromBottom (6);
    report.setBounds (area);
}
