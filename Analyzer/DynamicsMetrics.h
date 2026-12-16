#pragma once
//
// DynamicsMetrics.h  -  Austin Goertz
//
// Dynamic range analysis built on the measurements ProWav already makes.
// Header-only: pure functions, no threads, no UI, so it is easy to test and to explain.
//
// Two time scales of dynamics:
//   Micro-dynamics: how far peaks stick out above the loudness (transients, punch).
//     PLR  = true peak - integrated loudness           (whole track, one number)
//     PSR  = window true peak - short-term loudness    (every 100 ms over a 3 s window)
//     Crest factor = sample peak - RMS                  (classic engineering version of PLR)
//     Limiting and fast compression lower all three.
//   Macro-dynamics: how much the loudness moves over seconds (verse vs chorus).
//     LRA  = spread of short-term loudness, 10th to 95th percentile (EBU Tech 3342)
//     Slow compression and levelling lower it.
//
// None of these depend on overall level, so a quiet unmastered mix compares fairly
// with a loud mastered reference.
//
#include "ProWav.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace DynamicsMetrics
{
    constexpr double notAvailable{std::numeric_limits<double>::quiet_NaN()};

    // LRA compares short-term (3 s) loudness readings with each other. Below about 10 s there
    // are too few of them for the range to mean anything (a 5 s clip reads 0.0 LU), so LRA is
    // reported as n/a.
    constexpr double minimumLraSeconds{10.0};

    // Every dynamics number for one piece of audio (a full mix or one stem).
    struct Summary
    {
        bool valid{};                         // analyzed and not silent
        double durationSeconds{};
        double truePeakDbTP{notAvailable};
        double integratedLUFS{notAvailable};
        double plrDb{notAvailable};           // micro, whole track
        double crestFactorDb{notAvailable};   // micro, whole track
        double psrMedianDb{notAvailable};     // micro, typical moment
        double psrMinDb{notAvailable};        // micro, most squashed moment
        double lraLU{notAvailable};           // macro (libebur128's value)
        double lraLowLUFS{notAvailable};      // 10th percentile of gated short-term loudness
        double lraHighLUFS{notAvailable};     // 95th percentile (the band LRA measures, for graphs)
    };

    struct PsrReading
    {
        double timeSeconds{};
        double psrDb{};
    };

    // Linear-interpolated percentile, p in 0..1.
    inline double percentile(std::vector<double> values, double p)
    {
        if (values.empty())
            return notAvailable;
        std::sort(values.begin(), values.end());
        const double position{p * static_cast<double>(values.size() - 1)};
        const auto below{static_cast<std::size_t>(std::floor(position))};
        const auto above{std::min(below + 1, values.size() - 1)};
        const double fraction{position - static_cast<double>(below)};
        return (1.0 - fraction) * values[below] + fraction * values[above];
    }

    // PSR over time: true peak of each 3 s window minus that window's loudness.
    // Near-silent windows (below -70 LUFS, the EBU absolute gate) are skipped.
    inline std::vector<PsrReading> psrHistory(const ProWav& audio)
    {
        std::vector<PsrReading> history{};
        for (const auto& reading : audio.getShortTermLoudness())
            if (std::isfinite(reading.lufs) && reading.lufs > -70.0 && std::isfinite(reading.truePeakDbTP))
                history.push_back({reading.timeSeconds, reading.truePeakDbTP - reading.lufs});
        return history;
    }

    // The short-term values LRA is computed from (EBU Tech 3342 gating):
    // above -70 LUFS, and no more than 20 LU below their energy average.
    inline std::vector<double> gatedShortTerm(const ProWav& audio)
    {
        std::vector<double> loud{};
        double energy{};
        for (const auto& reading : audio.getShortTermLoudness())
            if (std::isfinite(reading.lufs) && reading.lufs > -70.0)
            {
                loud.push_back(reading.lufs);
                energy += std::pow(10.0, reading.lufs / 10.0);
            }
        if (loud.empty())
            return loud;

        const double relativeGate{10.0 * std::log10(energy / static_cast<double>(loud.size())) - 20.0};
        std::vector<double> gated{};
        for (double lufs : loud)
            if (lufs > relativeGate)
                gated.push_back(lufs);
        return gated;
    }

    inline Summary summarise(const ProWav& audio)
    {
        Summary s{};
        s.durationSeconds = audio.getDurationSeconds();

        // A silent stem has -inf loudness: no dynamics to speak of.
        if (!audio.isAnalyzed() || !std::isfinite(audio.getIntegratedLUFS())
            || !std::isfinite(audio.getTruePeakDbTP()))
            return s;

        s.valid = true;
        s.truePeakDbTP = audio.getTruePeakDbTP();
        s.integratedLUFS = audio.getIntegratedLUFS();
        s.plrDb = s.truePeakDbTP - s.integratedLUFS;
        if (std::isfinite(audio.getPeakDbFS()) && std::isfinite(audio.getRmsDbFS()))
            s.crestFactorDb = audio.getPeakDbFS() - audio.getRmsDbFS();

        if (s.durationSeconds >= minimumLraSeconds)
        {
            s.lraLU = audio.getLoudnessRange();
            const auto gated{gatedShortTerm(audio)};
            s.lraLowLUFS = percentile(gated, 0.10);
            s.lraHighLUFS = percentile(gated, 0.95);
        }

        std::vector<double> psr{};
        for (const auto& reading : psrHistory(audio))
            psr.push_back(reading.psrDb);
        if (!psr.empty())
        {
            s.psrMedianDb = percentile(psr, 0.5);
            s.psrMinDb = *std::min_element(psr.begin(), psr.end());
        }
        return s;
    }

    // Plain-language comparison of the user's recording against the reference (stem).
    // Differences under 1 dB / 1 LU are treated as "about the same".
    inline juce::StringArray compare(const Summary& reference, const Summary& mix,
                                     const juce::String& stemName)   // mix = the user's recording
    {
        juce::StringArray lines{};
        if (!reference.valid || !mix.valid)
        {
            lines.add(!reference.valid
                ? "Reference " + stemName + " is silent or not analyzed, so there are no dynamics to compare."
                : juce::String{"The recording is silent or not analyzed, so there are no dynamics to compare."});
            return lines;
        }

        const auto amount = [](double value) { return juce::String{std::abs(value), 1}; };
        constexpr double threshold{1.0};
        int moreCompressed{}, lessCompressed{};     // votes for the overall verdict

        // Level (context, not dynamics)
        const double loudness{mix.integratedLUFS - reference.integratedLUFS};
        if (std::abs(loudness) >= threshold)
            lines.add("Level: the recording is " + amount(loudness) + " LU "
                + (loudness < 0 ? "quieter" : "louder") + ". The measures below don't depend on level.");

        // Macro-dynamics: LRA
        if (std::isfinite(reference.lraLU) && std::isfinite(mix.lraLU))
        {
            const double d{mix.lraLU - reference.lraLU};
            if (std::abs(d) < threshold)
                lines.add("Macro (LRA): within 1 LU of the reference. Loudness moves over time by a similar amount.");
            else
            {
                lines.add("Macro (LRA): " + amount(d) + " LU " + (d < 0 ? "less" : "more")
                    + " loudness range. Loud and quiet sections are " + (d < 0 ? "closer together" : "further apart")
                    + ", so it is " + (d < 0 ? "MORE" : "LESS") + " compressed over time than the reference.");
                (d < 0 ? moreCompressed : lessCompressed)++;
            }
        }
        else
            lines.add("Macro (LRA): needs at least 10 s of audio in both the recording and the reference.");

        // Micro-dynamics: PLR
        {
            const double d{mix.plrDb - reference.plrDb};
            if (std::abs(d) < threshold)
                lines.add("Micro (PLR): within 1 dB of the reference. Peaks stand out by a similar amount.");
            else
            {
                lines.add("Micro (PLR): peaks sit " + amount(d) + " dB " + (d < 0 ? "closer to" : "further above")
                    + " the loudness, so transients are " + (d < 0 ? "MORE" : "LESS")
                    + " limited/compressed than the reference.");
                (d < 0 ? moreCompressed : lessCompressed)++;
            }
        }

        // Micro over time: the most squashed 3 s section
        if (std::isfinite(reference.psrMinDb) && std::isfinite(mix.psrMinDb))
        {
            const double d{mix.psrMinDb - reference.psrMinDb};
            if (std::abs(d) >= threshold)
                lines.add("Densest section (min PSR): " + amount(d) + " dB " + (d < 0 ? "lower" : "higher")
                    + " than the reference's, so its most squashed moment is " + (d < 0 ? "more" : "less")
                    + " squashed.");
        }

        // Overall verdict
        if (moreCompressed > 0 && lessCompressed == 0)
            lines.add("Overall: the recording is MORE compressed than the reference " + stemName + ".");
        else if (lessCompressed > 0 && moreCompressed == 0)
            lines.add("Overall: the recording is LESS compressed than the reference " + stemName + ".");
        else if (moreCompressed > 0 && lessCompressed > 0)
            lines.add("Overall: mixed result. One time scale is more compressed and the other less.");
        else
            lines.add("Overall: dynamics match the reference closely.");

        if (reference.durationSeconds < 30.0 || mix.durationSeconds < 30.0)
            lines.add("Note: LRA is designed for whole songs. On excerpts under 30 s, treat it with caution.");
        if (stemName != "Full mix")
            lines.add("Note: the reference stem comes from stem separation, the recording doesn't. Bleed in a "
                      "separated stem fills gaps between notes, which can make it read as more compressed.");
        return lines;
    }
}
