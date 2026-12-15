#include <cmath>
#include <iostream>
#include "stem/MdxStft.h"

int main() {
    try {
        stem::MdxStft stft(256);
        const int length = stft.samples();
        std::vector<float> input(static_cast<std::size_t>(length) * 2);
        for (int i = 0; i < length; ++i) {
            input[i] = 0.2f;
            input[length + i] = static_cast<float>(0.3 * std::cos(2 * demucs::dsp::kPi * 32 * i / stft.fft_size));
        }
        const auto spectrum = stft.forward(input.data());
        const int t = 128;
        const auto at = [&](int plane, int frequency) {
            return spectrum[(static_cast<std::size_t>(plane) * stft.frequencies + frequency) * stft.times() + t];
        };
        // Analytic periodic-Hann spectra independently check amplitude, packing,
        // channel order and FFT sign; a round trip alone can hide paired errors.
        if (std::abs(at(0, 0) - 204.8f) > 0.001f || std::abs(at(0, 1) + 102.4f) > 0.001f ||
            std::abs(at(2, 32) - 153.6f) > 0.001f || std::abs(at(3, 32)) > 0.001f)
            throw std::runtime_error("MDX STFT packing/amplitude mismatch");
        const auto output = stft.inverse(spectrum.data());
        double error = 0, power = 0;
        for (int channel = 0; channel < 2; ++channel)
            for (int i = stft.fft_size; i < length - stft.fft_size; ++i) {
                const auto index = static_cast<std::size_t>(channel) * length + i;
                const double difference = output[index] - input[index];
                error += difference * difference;
                power += static_cast<double>(input[index]) * input[index];
            }
        const double snr = 10 * std::log10(power / std::max(error, 1e-30));
        if (snr < 100) throw std::runtime_error("MDX STFT reconstruction error exceeds tolerance");
        std::cout << "MDX analytic spectrum and stereo reconstruction passed (" << snr << " dB)\n";
        return 0;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
