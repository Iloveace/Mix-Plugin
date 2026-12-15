#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <stdexcept>
#include <vector>
#include "demucs/fft.hpp"

namespace stem {
// MDX23C DrumSep checkpoint convention: periodic Hann, center=True,
// reflect padding, unnormalized FFT, [L.real,L.imag,R.real,R.imag][frequency][time].
// This is not Demucs v4's padded STFT convention.
class MdxStft {
public:
    static constexpr int fft_size = 2048;
    static constexpr int hop = 512;
    static constexpr int frequencies = 1024; // Drop only Nyquist, as in the checkpoint.
    explicit MdxStft(int times) : times_(times), samples_((times - 1) * hop), fft_(fft_size) {
        if (times < 2) throw std::runtime_error("Invalid MDX time dimension");
        window_.resize(fft_size);
        for (int i = 0; i < fft_size; ++i)
            window_[i] = static_cast<float>(0.5 - 0.5 * std::cos(2 * demucs::dsp::kPi * i / fft_size));
    }
    int samples() const { return samples_; }
    int times() const { return times_; }
    std::size_t elements() const { return static_cast<std::size_t>(4) * frequencies * times_; }
    std::vector<float> forward(const float* planar) const {
        std::vector<float> spectrum(elements()), frame(fft_size), re(fft_size / 2 + 1), im(re.size());
        std::vector<float> scratch(fft_.scratch_floats());
        for (int channel = 0; channel < 2; ++channel) {
            for (int t = 0; t < times_; ++t) {
                for (int i = 0; i < fft_size; ++i) {
                    const int position = reflect(t * hop + i - fft_size / 2, samples_);
                    frame[i] = planar[static_cast<std::size_t>(channel) * samples_ + position] * window_[i];
                }
                fft_.forward(frame.data(), re.data(), im.data(), scratch.data());
                for (int f = 0; f < frequencies; ++f) {
                    spectrum[index(channel * 2, f, t)] = re[f];
                    spectrum[index(channel * 2 + 1, f, t)] = im[f];
                }
            }
        }
        return spectrum;
    }
    std::vector<float> inverse(const float* spectrum) const {
        const int padded = samples_ + fft_size;
        std::vector<float> result(static_cast<std::size_t>(samples_) * 2);
        std::vector<double> weight(padded, 0), accumulation(padded);
        for (int t = 0; t < times_; ++t)
            for (int i = 0; i < fft_size; ++i)
                weight[t * hop + i] += static_cast<double>(window_[i]) * window_[i];
        std::vector<float> re(fft_size / 2 + 1), im(re.size()), frame(fft_size), scratch(fft_.scratch_floats());
        for (int channel = 0; channel < 2; ++channel) {
            std::fill(accumulation.begin(), accumulation.end(), 0);
            for (int t = 0; t < times_; ++t) {
                re.back() = im.back() = 0;
                for (int f = 0; f < frequencies; ++f) {
                    re[f] = spectrum[index(channel * 2, f, t)];
                    im[f] = spectrum[index(channel * 2 + 1, f, t)];
                }
                fft_.inverse(re.data(), im.data(), frame.data(), scratch.data());
                for (int i = 0; i < fft_size; ++i)
                    accumulation[t * hop + i] += static_cast<double>(frame[i]) * window_[i];
            }
            for (int i = 0; i < samples_; ++i) {
                const int position = i + fft_size / 2;
                if (weight[position] < 1e-12) throw std::runtime_error("Invalid inverse STFT window coverage");
                result[static_cast<std::size_t>(channel) * samples_ + i] =
                    static_cast<float>(accumulation[position] / weight[position]);
            }
        }
        return result;
    }
    static int reflect(int index, int length) {
        if (length < 2) return 0;
        const int period = 2 * (length - 1);
        index %= period;
        if (index < 0) index += period;
        return index < length ? index : period - index;
    }
private:
    std::size_t index(int plane, int f, int t) const {
        return (static_cast<std::size_t>(plane) * frequencies + f) * times_ + t;
    }
    int times_, samples_;
    demucs::dsp::RealFft fft_;
    std::vector<float> window_;
};
} // namespace stem
