//
// Sample-rate conversion for the reference track.
// Header-only on purpose, so no build-file changes are needed.
//
// Method: Kaiser-windowed sinc interpolation, evaluated directly for every output sample.
//  - Works for any ratio (44.1k -> 48k, 96k -> 44.1k, ...), no lookup of "nice" ratios needed.
//  - When DOWNsampling, the kernel is stretched so it also acts as the anti-alias low-pass
//    filter (without that, content above the new Nyquist would fold back into the audible range).
//
// This is slow-ish (about 64-130 multiply-adds per output sample), so call it from a background
// thread, never from the message thread or the audio thread. `cancelled` is polled regularly so a
// superseded job can bail out early.
//
#pragma once
#include <JuceHeader.h>
#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <vector>

namespace Resampler
{
    namespace detail
    {
        constexpr int    zeroCrossings = 32;    // kernel half-width, in input samples (when not downsampling)
        constexpr double kaiserBeta    = 9.0;   // window shape: roughly -90 dB stop-band
        constexpr int    tableRes      = 256;   // lookup-table entries per input sample
        constexpr double pi            = 3.14159265358979323846;

        inline double besselI0 (double x)
        {
            double sum = 1.0, term = 1.0;
            const double q = x * x * 0.25;

            for (int k = 1; k < 80; ++k)
            {
                term *= q / ((double) k * (double) k);
                sum  += term;

                if (term < 1.0e-16 * sum)
                    break;
            }

            return sum;
        }

        // windowed sinc, tabulated once: table[i] = sinc(x) * kaiser(x / zeroCrossings), x = i / tableRes
        struct Kernel
        {
            Kernel() : table ((size_t) (zeroCrossings * tableRes + 2), 0.0)
            {
                const double i0Beta = besselI0 (kaiserBeta);

                for (size_t i = 0; i < table.size(); ++i)
                {
                    const double x = (double) i / (double) tableRes;
                    const double r = x / (double) zeroCrossings;

                    const double window = r < 1.0 ? besselI0 (kaiserBeta * std::sqrt (1.0 - r * r)) / i0Beta
                                                  : 0.0;
                    const double sinc   = x < 1.0e-12 ? 1.0 : std::sin (pi * x) / (pi * x);

                    table[i] = sinc * window;
                }
            }

            std::vector<double> table;
        };

        // returns false if cancelled part-way through
        inline bool resampleChannel (const float* in, int inLen,
                                     float* out, int outLen,
                                     double inRate, double outRate,
                                     const Kernel& kernel,
                                     const std::function<bool()>& cancelled)
        {
            const double ratio     = inRate / outRate;          // input samples consumed per output sample
            const double scale     = std::max (1.0, ratio);     // > 1 when downsampling: lowers the cutoff to the new Nyquist
            const double halfWidth = (double) zeroCrossings * scale;
            const double step      = (double) tableRes / scale; // table entries per input sample
            const int    maxIndex  = zeroCrossings * tableRes;
            const double* tab      = kernel.table.data();

            for (int n = 0; n < outLen; ++n)
            {
                if ((n & 4095) == 0 && cancelled && cancelled())
                    return false;

                const double pos   = (double) n * ratio;        // where this output sample sits, in input samples
                const int    first = std::max (0, (int) std::ceil (pos - halfWidth));
                const int    last  = std::min (inLen - 1, (int) std::floor (pos + halfWidth));

                double acc = 0.0;
                double t   = (pos - (double) first) * step;     // signed table position, falls by `step` per tap

                for (int i = first; i <= last; ++i, t -= step)
                {
                    const double at   = std::abs (t);
                    const int    idx  = std::min ((int) at, maxIndex);
                    const double frac = at - (double) idx;

                    acc += (double) in[i] * (tab[idx] + frac * (tab[idx + 1] - tab[idx]));
                }

                out[n] = (float) (acc / scale);
            }

            return true;
        }
    }

    // Returns a new buffer at outRate, or nullptr if `cancelled` returned true.
    inline std::shared_ptr<juce::AudioBuffer<float>> resample (const juce::AudioBuffer<float>& in,
                                                               double inRate, double outRate,
                                                               const std::function<bool()>& cancelled = {})
    {
        const int inLen  = in.getNumSamples();
        const int outLen = std::max (1, (int) std::floor ((double) inLen * outRate / inRate));

        auto out = std::make_shared<juce::AudioBuffer<float>> (in.getNumChannels(), outLen);
        const detail::Kernel kernel;

        for (int ch = 0; ch < in.getNumChannels(); ++ch)
            if (! detail::resampleChannel (in.getReadPointer (ch), inLen,
                                           out->getWritePointer (ch), outLen,
                                           inRate, outRate, kernel, cancelled))
                return nullptr;

        return out;
    }
}
