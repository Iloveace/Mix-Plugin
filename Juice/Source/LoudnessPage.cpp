#include "LoudnessPage.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace
{
juce::String number(double value)
{
    if (std::isnan(value))
        return "n/a";
    if (!std::isfinite(value))
        return value < 0 ? "-inf" : "+inf";
    return juce::String{value, 2};
}

juce::String difference(double source, double reference)
{
    return std::isfinite(source) && std::isfinite(reference)
        ? number(source - reference) : "n/a";
}

std::optional<double> momentaryAt(const ProWav& audio, double time)
{
    const auto& history{audio.getMomentaryLoudness()};
    auto next{std::upper_bound(history.begin(), history.end(), time + 0.00001,
        [](double timestamp, const ProWav::MomentaryLoudness& value)
        { return timestamp < value.timeSeconds; })};
    if (next == history.begin() || time > audio.getDurationSeconds() + 0.00001)
        return {};
    return std::prev(next)->lufs;
}

juce::String statusText(const TrackAnalysis::Snapshot& snapshot)
{
    if (snapshot.status == TrackAnalysis::Status::empty)
        return "Not analyzed";
    return snapshot.fileName + ": " + snapshot.message;
}

juce::String statusText(const JuiceAudioProcessor::RecordingAnalysis& analysis)
{
    if (analysis.status == JuiceAudioProcessor::RecordingAnalysis::Status::empty)
        return "Not analyzed";
    return analysis.message;
}
}

LoudnessPage::LoudnessPage(JuiceAudioProcessor& p) : processor{p}
{
    for (auto* button : {&analyzeButton, &cancelButton, &loadMixButton})
        addAndMakeVisible(button);
    comparisonSelector.addItem("Recording", 1);
    comparisonSelector.addItem("Analyzed user mix", 2);
    comparisonSelector.setSelectedId(1, juce::dontSendNotification);
    comparisonSelector.onChange = [this] { dirty = true; };
    addAndMakeVisible(comparisonSelector);
    loadMixButton.onClick = [this] { chooseMix(); };
    // Analyze both: the reference (stem separation, only if not done yet) and the recording.
    analyzeButton.onClick = [this]
    {
        if (comparisonSelector.getSelectedId() == 2)
        {
            const auto status{processor.getTrackAnalysis().get(TrackAnalysis::Source::reference).status};
            if (status != TrackAnalysis::Status::ready && status != TrackAnalysis::Status::running)
                processor.analyzeReference();
            return;
        }
        const auto problems{processor.analyzeReferenceAndRecording()};
        if (problems.isNotEmpty())
            juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::InfoIcon, "Analyze", problems);
    };
    cancelButton.onClick = [this]
    {
        processor.getTrackAnalysis().cancel(TrackAnalysis::Source::reference);
        processor.getTrackAnalysis().cancel(TrackAnalysis::Source::mix);
    };

    int id{1};
    for (auto stem : {Track::Stem::fullMix, Track::Stem::vocals, Track::Stem::bass,
         Track::Stem::other, Track::Stem::drums, Track::Stem::crash, Track::Stem::hiHat,
         Track::Stem::kick, Track::Stem::ride, Track::Stem::snare, Track::Stem::toms})
    {
        stemSelector.addItem(Track::getStemName(stem), id);
        anchorSelector.addItem(Track::getStemName(stem), id++);
    }
    stemSelector.setSelectedId(2);
    anchorSelector.setSelectedId(5);
    stemSelector.onChange = anchorSelector.onChange = [this] { dirty = true; };
    stemLabel.setText("Stem", juce::dontSendNotification);
    anchorLabel.setText("Anchor", juce::dontSendNotification);
    for (auto* component : {static_cast<juce::Component*>(&stemSelector),
         static_cast<juce::Component*>(&anchorSelector), static_cast<juce::Component*>(&stemLabel),
         static_cast<juce::Component*>(&anchorLabel), static_cast<juce::Component*>(&historyTime),
         static_cast<juce::Component*>(&timeLabel), static_cast<juce::Component*>(&report)})
        addAndMakeVisible(component);

    report.setMultiLine(true);
    report.setReadOnly(true);
    report.setScrollbarsShown(true);
    report.setFont(juce::Font{juce::FontOptions{juce::Font::getDefaultMonospacedFontName(), 13.0f, juce::Font::plain}});
    historyTime.setSliderStyle(juce::Slider::LinearHorizontal);
    historyTime.setTextBoxStyle(juce::Slider::TextBoxRight, false, 75, 24);
    historyTime.setTextValueSuffix(" s");
    historyTime.setRange(0.0, 1.0, 0.001);
    historyTime.onValueChange = [this] { dirty = true; };
    timeLabel.setText("Momentary at", juce::dontSendNotification);
    startTimerHz(5);
    timerCallback();
}

LoudnessPage::~LoudnessPage()
{
    stopTimer();
}

void LoudnessPage::chooseMix()
{
    chooser = std::make_unique<juce::FileChooser>("Choose user mix", juce::File{}, processor.getReferenceFileWildcard());
    juce::Component::SafePointer<LoudnessPage> safe{this};
    chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [safe](const juce::FileChooser& dialog)
        {
            if (!safe) return;
            const auto file{dialog.getResult()};
            if (file.existsAsFile())
            {
                safe->comparisonSelector.setSelectedId(2);
                safe->processor.getTrackAnalysis().start(TrackAnalysis::Source::mix, file);
            }
        });
}

void LoudnessPage::timerCallback()
{
    auto newReference{processor.getTrackAnalysis().get(TrackAnalysis::Source::reference)};
    auto newRecording{processor.getRecordingAnalysis()};
    auto newMix{processor.getTrackAnalysis().get(TrackAnalysis::Source::mix)};
    const auto input{processor.getReferenceTrack().status};
    const bool recordingNow{processor.getState().getRawParameterValue("record")->load() > 0.5f};
    analyzeButton.setEnabled(!recordingNow
        && newRecording.status != JuiceAudioProcessor::RecordingAnalysis::Status::running);
    cancelButton.setEnabled(newReference.status == TrackAnalysis::Status::running || newMix.status == TrackAnalysis::Status::running);
    if (referenceRevision != newReference.revision || recordingRevision != newRecording.revision
        || inputStatus != input || mixRevision != newMix.revision)
    {
        referenceRevision = newReference.revision;
        recordingRevision = newRecording.revision;
        mixRevision = newMix.revision;
        mix = std::move(newMix);
        inputStatus = input;
        reference = std::move(newReference);
        recording = std::move(newRecording);
        dirty = true;
    }
    if (dirty)
    {
        double duration{reference.track ? reference.track->getStem(Track::Stem::fullMix).getDurationSeconds() : 0.0};
        if (comparisonSelector.getSelectedId() == 2 && mix.track)
            duration = std::max(duration, mix.track->getStem(Track::Stem::fullMix).getDurationSeconds());
        else if (comparisonSelector.getSelectedId() == 1 && recording.audio)
            duration = std::max(duration, recording.audio->getDurationSeconds());
        historyTime.setRange(0.0, std::max(0.001, duration), 0.001);
        dirty = false;
        refresh();
        repaint();
    }
}

void LoudnessPage::refresh()
{
    const auto stem{static_cast<Track::Stem>(stemSelector.getSelectedId() - 1)};
    const auto anchor{static_cast<Track::Stem>(anchorSelector.getSelectedId() - 1)};
    const double time{historyTime.getValue()};
    const bool compareMix{comparisonSelector.getSelectedId() == 2};
    juce::String text{"Reference: " + statusText(reference) + "\nRecording: " + statusText(recording)
        + "\nUser mix: " + statusText(mix) + "\n\n"};
    if (compareMix)
        text += "Comparing matching stems of the reference and imported user mix. Use Load user mix to separate a file.\n\n";
    else
    {
        text += "Load a reference and record on Input, then click Analyze. The recording is compared,\n";
        text += "as it is, with the selected stem of the reference. Momentary timestamps are relative\n";
        text += "to each one's start.\n\n";
    }
    text += "Selected: " + Track::getStemName(stem) + " | Anchor: " + Track::getStemName(anchor) + "\n";
    const ProWav* refAudio{reference.track ? &reference.track->getStem(stem) : nullptr};
    const ProWav* mixAudio{compareMix ? (mix.track ? &mix.track->getStem(stem) : nullptr) : recording.audio.get()};
    text += compareMix ? "Measurement              Reference     User mix      Mix - ref\n"
                       : "Measurement              Reference     Recording     Rec - ref\n";
    const auto row = [&](const juce::String& name, double ref, double user)
    {
        text += name.paddedRight(' ', 25)
            + (refAudio ? number(ref) : "n/a").paddedRight(' ', 14)
            + (mixAudio ? number(user) : "n/a").paddedRight(' ', 14)
            + (refAudio && mixAudio ? difference(user, ref) : "n/a") + "\n";
    };
    row("Sample peak (dBFS)", refAudio ? refAudio->getPeakDbFS() : 0, mixAudio ? mixAudio->getPeakDbFS() : 0);
    row("True peak (dBTP)", refAudio ? refAudio->getTruePeakDbTP() : 0, mixAudio ? mixAudio->getTruePeakDbTP() : 0);
    row("RMS (dBFS)", refAudio ? refAudio->getRmsDbFS() : 0, mixAudio ? mixAudio->getRmsDbFS() : 0);
    row("Integrated (LUFS / LU)", refAudio ? refAudio->getIntegratedLUFS() : 0, mixAudio ? mixAudio->getIntegratedLUFS() : 0);
    const auto refMomentary{refAudio ? momentaryAt(*refAudio, time) : std::optional<double>{}};
    const auto mixMomentary{mixAudio ? momentaryAt(*mixAudio, time) : std::optional<double>{}};
    text += "Momentary @ " + juce::String{time, 3} + " s: reference "
        + (refMomentary ? number(*refMomentary) : "n/a") + (compareMix ? " LUFS | user mix " : " LUFS | recording ")
        + (mixMomentary ? number(*mixMomentary) : "n/a") + " LUFS | delta "
        + (refMomentary && mixMomentary ? difference(*mixMomentary, *refMomentary) : "n/a") + " LU\n";
    text += "(n/a before 400 ms or beyond a file's duration.)\n";

    const auto trackInfo = [&](const juce::String& name, const std::shared_ptr<const Track>& track)
    {
        if (!track) return;
        const auto value = [](const std::function<double()>& calculation)
        {
            try { return number(calculation()); }
            catch (const std::exception&) { return juce::String{"n/a"}; }
        };
        text += "\n" + name + ":\n";
        text += "  Stem/mix RMS: " + value([&] { return track->getStemToMixRatioDb(stem); }) + " dB";
        text += " | Stem/anchor RMS: " + value([&] { return track->getRelativeLoudnessDb(stem, anchor); }) + " dB\n";
        text += "  Share of summed stem power: "
            + value([&] { return track->getEnergyShare(stem); }) + "% (drum parts use drum-only total)\n";
        for (bool drums : {false, true})
        {
            text += drums ? "  Drum LUFS rank: " : "  Main LUFS rank: ";
            for (const auto& ranked : track->getLoudnessRanking(drums))
                text += ranked.name + " (" + number(ranked.integratedLUFS) + ")  ";
            text += "\n";
        }
    };
    trackInfo("Reference", reference.track);
    if (compareMix)
    {
        trackInfo("User mix", mix.track);
        if (reference.track && mix.track)
        {
            text += "\nPer-stem RMS deltas (user mix minus reference):\n";
            for (bool drums : {false, true})
                for (const auto& delta : mix.track->getStemDeltas(*reference.track, drums))
                    text += delta.name + ": " + (delta.rmsDb ? number(*delta.rmsDb) : "n/a") + " dB\n";
        }
    }
    report.setText(text, false);
    report.setCaretPosition(0);     // keep the status lines at the top in view
}

void LoudnessPage::drawHistory(juce::Graphics& g, const ProWav* audio, juce::Colour colour)
{
    if (!audio || historyBounds.isEmpty())
        return;
    juce::Path path{};
    bool started{};
    const double duration{historyTime.getMaximum()};
    for (const auto& reading : audio->getMomentaryLoudness())
    {
        if (!std::isfinite(reading.lufs))
        {
            started = false;
            continue;
        }
        const float x{historyBounds.getX() + static_cast<float>(reading.timeSeconds / duration) * historyBounds.getWidth()};
        const float y{historyBounds.getBottom()
            - static_cast<float>(juce::jlimit(0.0, 1.0, (reading.lufs + 80.0) / 90.0)) * historyBounds.getHeight()};
        if (!started) path.startNewSubPath(x, y); else path.lineTo(x, y);
        started = true;
    }
    g.setColour(colour);
    g.strokePath(path, juce::PathStrokeType{1.5f});
}

void LoudnessPage::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour{0xff2b2b2b});
    g.setColour(juce::Colour{0xff181818});
    g.fillRect(historyBounds);
    const auto stem{static_cast<Track::Stem>(stemSelector.getSelectedId() - 1)};
    drawHistory(g, reference.track ? &reference.track->getStem(stem) : nullptr, juce::Colours::lightskyblue);
    const bool compareMix{comparisonSelector.getSelectedId() == 2};
    drawHistory(g, compareMix ? (mix.track ? &mix.track->getStem(stem) : nullptr) : recording.audio.get(), juce::Colours::orange);
    g.setColour(juce::Colours::white);
    g.drawText(compareMix ? "Momentary LUFS (-80 to +10): blue reference stem / orange user-mix stem"
                         : "Momentary LUFS (-80 to +10): blue reference stem / orange recording",
        historyBounds.reduced(4).removeFromTop(18), juce::Justification::topLeft);
    const float cursor{historyBounds.getX()
        + static_cast<float>(historyTime.getValue() / historyTime.getMaximum()) * historyBounds.getWidth()};
    g.drawVerticalLine(static_cast<int>(cursor), static_cast<float>(historyBounds.getY()),
        static_cast<float>(historyBounds.getBottom()));
}

void LoudnessPage::resized()
{
    auto area{getLocalBounds().reduced(12)};
    auto buttons{area.removeFromTop(30)};
    analyzeButton.setBounds(buttons.removeFromLeft(120).reduced(2));
    cancelButton.setBounds(buttons.removeFromLeft(145).reduced(2));
    loadMixButton.setBounds(buttons.removeFromLeft(140).reduced(2));
    comparisonSelector.setBounds(buttons.removeFromLeft(180).reduced(2));
    auto selectors{area.removeFromTop(32)};
    stemLabel.setBounds(selectors.removeFromLeft(40));
    stemSelector.setBounds(selectors.removeFromLeft(150).reduced(2));
    anchorLabel.setBounds(selectors.removeFromLeft(60).reduced(2));
    anchorSelector.setBounds(selectors.removeFromLeft(150).reduced(2));
    auto timeRow{area.removeFromBottom(30)};
    timeLabel.setBounds(timeRow.removeFromLeft(110));
    historyTime.setBounds(timeRow);
    historyBounds = area.removeFromBottom(100).reduced(2);
    report.setBounds(area.reduced(2));
}
