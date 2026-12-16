//
// Created by Cade McBeth on 2026-12-14.
//
#pragma once
#include <JuceHeader.h>
#include "SpectrumAnalyzer.h"

// Defines a band struct. Contains the type of
// band, and both high and low freq. points of the band.
struct Band
{
    juce::String name;
    float lowHz;
    float highHz;
};

// A set of Band structs. Source is the name of the set
struct BandSet
{
    juce::String source;
    std::vector<Band> bands;
};

struct BandResult
{
    juce::String name;
    float userDb;    // after loudness normalization
    float refDb;     // after loudness normalization
    float diffDb;    // user - ref (positive = user has more energy here)
};

inline const std::vector<BandSet>& getBandSets()
{
    static const std::vector<BandSet> sets =
    {
        { "Full Mix", {
                { "Sub",         40,    60 },
                { "Bass",        60,   250 },
                { "Low-mid",    250,   500 },
                { "Mid",        500,  2000 },
                { "Upper-mid", 2000,  4000 },
                { "Presence",  4000,  6000 },
                { "Air",       6000, 16000 } } },

        { "Vocals", {
                { "Low rumble",  80,   200 },
                { "Warmth",     200,   500 },
                { "Body",       500,  2000 },
                { "Presence",  2000,  5000 },
                { "Sibilance", 5000,  9000 },
                { "Air",       9000, 16000 } } },

        { "Bass", {
                { "Sub",         40,    80 },
                { "Fundamental", 80,   200 },
                { "Low-mid",    200,   500 },
                { "Definition", 500,  2000 },
                { "Attack",    2000,  5000 } } },

        { "Drums", {
                { "Kick thump",  40,   100 },
                { "Body",       100,   250 },
                { "Boxiness",   250,   800 },
                { "Attack",     800,  5000 },
                { "Cymbals",   5000, 16000 } } },

        { "Kick", {
                { "Sub",         35,    60 },
                { "Thump",       60,   120 },
                { "Boxiness",   120,   400 },
                { "Mid scoop",  400,  2000 },
                { "Click",     2000,  8000 } } },

        { "Snare", {
                { "Mud",        100,   180 },
                { "Body",       180,   350 },
                { "Boxiness",   350,   900 },
                { "Crack",      900,  5000 },
                { "Sizzle",    5000, 12000 } } },

        { "Toms", {
                { "Fundamental", 60,   150 },
                { "Body",       150,   300 },
                { "Boxiness",   300,   800 },
                { "Attack",     800,  4000 },
                { "Overtones", 4000, 10000 } } },

        { "Hi-Hat", {
                { "Low bleed",  150,   500 },
                { "Body",       500,  2000 },
                { "Bite",      2000,  6000 },
                { "Shimmer",   6000, 12000 },
                { "Air",      12000, 18000 } } },

        { "Crash", {
                { "Low wash",   200,   800 },
                { "Body",       800,  3000 },
                { "Presence",  3000,  7000 },
                { "Shimmer",   7000, 12000 },
                { "Air",      12000, 18000 } } },

        { "Ride", {
                { "Low wash",   200,   600 },
                { "Bell",       600,  2500 },
                { "Stick",     2500,  6000 },
                { "Shimmer",   6000, 12000 },
                { "Air",      12000, 18000 } } },

        { "Other", {
                { "Sub",         40,    60 },
                { "Bass",        60,   250 },
                { "Low-mid",    250,   500 },
                { "Mid",        500,  2000 },
                { "Upper-mid", 2000,  4000 },
                { "Presence",  4000,  6000 },
                { "Air",       6000, 16000 } } }
    };
    return sets;
}

// Look up a band set by stem name. Returns "Other" if set isn't found
inline const BandSet& getBandSetFor (const juce::String& stemName)
{
    const auto& sets = getBandSets();
    for (const auto& s : sets)
        if (s.source.equalsIgnoreCase(stemName))
            return s;
    return sets.back();   // "Other" is last
}

// Iterates through bins in given spectrum, gives average dB level of given band.
inline float averageBandDb (const std::vector<float>& spectrum, const Band& band, double sampleRate)
{
    float sum = 0;
    float count = 0;
    for (int bin = 0; bin < (int) spectrum.size(); bin++)
    {
        const float f = SpectrumAnalyzer::binToFrequency(bin, sampleRate);
        // Check if our current bin maps to given band
        if (band.lowHz <= f && f < band.highHz)
        {
            // if it does, add the db value held at the bin to our sum
            sum += spectrum[bin];
            count++;
        }
    }
    if (count > 0)
    {
        // return average of added db vals for the band
        return sum / count;
    }
    else
    {
        return -100;
    }
}

// Produces BandResult struct comparing source audio and ref audio for a given stem
inline std::vector<BandResult> compareBands (const std::vector<float>& userSpec,
                                             const std::vector<float>& refSpec,
                                             const juce::String& stemName,
                                             const double sampleRate)
{
    // Choose our Stem
    const BandSet& set = getBandSetFor (stemName);

    std::vector<float> userDb, refDb;
    float userMean = 0.0f, refMean = 0.0f;

    // Iterate through each band in the set.
    // Collect average dB for each band.
    // Accumulate mean values for normalization
    for (const auto& band : set.bands)
    {
        userDb.push_back (averageBandDb (userSpec, band, sampleRate));
        refDb.push_back  (averageBandDb (refSpec,  band, sampleRate));
        userMean += userDb.back();
        refMean  += refDb.back();
    }

    // Do actual mean calculation for user and ref
    userMean /= (float) set.bands.size();
    refMean  /= (float) set.bands.size();

    std::vector<BandResult> results;
    for (size_t i = 0; i < set.bands.size(); ++i)
    {
        // Subtract each sound's own average so we compare tone, not volume
        const float user = userDb[i] - userMean;
        const float ref = refDb[i]  - refMean;
        const float diff = user - ref;

        results.push_back ({ set.bands[i].name, user, ref, diff });
    }
    return results;
}

