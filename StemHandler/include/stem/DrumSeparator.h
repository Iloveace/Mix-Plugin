#pragma once
#include <array>
#include <cmath>
#include <functional>
#include <iostream>
#include <memory>
#include "demucs/overlap_add.hpp"
#include "demucs/session.hpp"
#include "stem/MdxStft.h"

namespace stem {
class DrumSeparator {
public:
    using Sink = std::function<void(std::int64_t count, const float* planar)>;
    using Progress = std::function<void(std::int64_t done, std::int64_t total)>;
    DrumSeparator(std::string model, demucs::SessionConfig options)
        : env_(ORT_LOGGING_LEVEL_WARNING, "mdx23c"), model_(std::move(model)), options_(std::move(options)),
          session_(demucs::create_session(env_, model_, options_, device_)) {
        if (session_.GetInputCount() != 1 || session_.GetOutputCount() != 1)
            throw std::runtime_error("Expected the SuperSep MDX23C single-input/single-output model");
        Ort::AllocatorWithDefaultOptions allocator;
        input_name_ = session_.GetInputNameAllocated(0, allocator).get();
        output_name_ = session_.GetOutputNameAllocated(0, allocator).get();
        auto input_type = session_.GetInputTypeInfo(0);
        auto output_type = session_.GetOutputTypeInfo(0);
        auto input_info = input_type.GetTensorTypeAndShapeInfo();
        auto output_info = output_type.GetTensorTypeAndShapeInfo();
        input_shape_ = input_info.GetShape();
        output_shape_ = output_info.GetShape();
        if (input_info.GetElementType() != ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT ||
            output_info.GetElementType() != ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT ||
            input_shape_.size() != 4 || (input_shape_[0] != 1 && input_shape_[0] != -1) ||
            input_shape_[1] != 4 || input_shape_[2] != MdxStft::frequencies)
            throw std::runtime_error("Model must accept float32 [1,4,1024,T] spectrograms");
        input_shape_[0] = 1;
        if (input_shape_[3] == -1) input_shape_[3] = 256;
        if (input_shape_[3] < 32 || input_shape_[3] > 4096)
            throw std::runtime_error("Unsupported model time dimension");
        stft_ = std::make_unique<MdxStft>(static_cast<int>(input_shape_[3]));
        if (output_shape_.size() != 4 && output_shape_.size() != 5)
            throw std::runtime_error("Expected a 4D or 5D predicted spectrogram output");
        output_shape_[0] = 1;
        const auto rank = output_shape_.size();
        if (output_shape_[rank - 1] == -1) output_shape_[rank - 1] = input_shape_[3];
        if (output_shape_[rank - 2] != MdxStft::frequencies || output_shape_.back() != input_shape_[3])
            throw std::runtime_error("Input/output spectrogram dimensions disagree");
        if (rank == 5 && output_shape_[2] != 4)
            throw std::runtime_error("Expected four real/imaginary output planes per stem");
        const auto count = rank == 5 ? output_shape_[1] : output_shape_[1] / 4;
        if (rank == 4 && output_shape_[1] % 4 != 0)
            throw std::runtime_error("Invalid flattened output channel dimension");
        if (count == 5) names_ = {"kick", "snare", "toms", "hi_hat", "cymbals"};
        else if (count == 6) names_ = {"kick", "snare", "toms", "hi_hat", "ride", "crash"};
        else throw std::runtime_error("Expected five or six MDX23C drum stems");
    }
    const std::vector<std::string>& names() const { return names_; }
    demucs::Device device() const { return device_; }
    void describe() const {
        std::cout << "[i] MDX23C: " << names_.size() << " stems, 44100 Hz stereo, nfft=2048 hop=512\n";
        std::cout << "[i] input " << input_name_ << " [1,4,1024," << stft_->times() << "]\n";
        std::cout << "[i] output " << output_name_ << " [";
        for (std::size_t i = 0; i < output_shape_.size(); ++i)
            std::cout << (i ? "," : "") << output_shape_[i];
        std::cout << "] backend=" << demucs::device_name(device_) << '\n';
        std::cout << "[i] stems:";
        for (const auto& name : names_) std::cout << ' ' << name;
        std::cout << '\n';
    }
    // Input is stereo planar float32 at 44100 Hz. Outputs stream in chronological
    // order, [stem][channel][count]. There is no independent stem normalization.
    void separate(const float* planar, std::int64_t samples, int overlap,
                  const Sink& sink, const Progress& progress = {}) {
        if (samples <= 0) throw std::runtime_error("The selected input is empty");
        if (overlap < 1 || overlap > 8) throw std::runtime_error("Overlap must be an integer from 1 to 8");
        const int chunk = stft_->samples();
        const int step = chunk / overlap;
        const int border = samples > 2 * (chunk - step) ? chunk - step : 0;
        const std::int64_t total = samples + 2 * border;
        demucs::OverlapAdd accumulated(static_cast<int>(names_.size()) * 2, chunk);
        std::vector<float> waveform(static_cast<std::size_t>(chunk) * 2), stems(names_.size() * waveform.size());
        std::vector<float> weights(chunk), ready, trimmed;
        const int fade = chunk / 10;
        for (std::int64_t offset = 0; offset < total; offset += step) {
            const int count = static_cast<int>(std::min<std::int64_t>(chunk, total - offset));
            for (int c = 0; c < 2; ++c) {
                for (int i = 0; i < chunk; ++i) {
                    int local = i;
                    if (i >= count) local = count > chunk / 2 ? MdxStft::reflect(i, count) : -1;
                    float value = 0;
                    if (local >= 0) {
                        std::int64_t source = offset + local - border;
                        if (source < 0) source = -source;
                        if (source >= samples) source = 2 * samples - 2 - source;
                        if (source >= 0 && source < samples)
                            value = planar[static_cast<std::size_t>(c) * samples + source];
                    }
                    waveform[static_cast<std::size_t>(c) * chunk + i] = value;
                }
            }
            auto spectrum = stft_->forward(waveform.data());
            auto predictions = infer(spectrum);
            for (std::size_t s = 0; s < names_.size(); ++s) {
                auto audio = stft_->inverse(predictions.data() + s * stft_->elements());
                std::copy(audio.begin(), audio.end(), stems.begin() + s * waveform.size());
            }
            for (int i = 0; i < chunk; ++i) {
                float value = 1;
                if (overlap > 1 && offset != 0 && i < fade) value = static_cast<float>(i) / (fade - 1);
                if (overlap > 1 && offset + step < total && i >= chunk - fade)
                    value = std::min(value, static_cast<float>(chunk - i - 1) / (fade - 1));
                weights[i] = value;
            }
            accumulated.add(offset, stems.data(), chunk, count, weights.data());
            const auto start = accumulated.base();
            const auto length = accumulated.flush(std::min<std::int64_t>(offset + step, total), ready);
            const auto first = std::max<std::int64_t>(start, border);
            const auto last = std::min<std::int64_t>(start + length, border + samples);
            if (last > first) {
                const auto keep = last - first;
                trimmed.resize(names_.size() * 2 * keep);
                for (std::size_t plane = 0; plane < names_.size() * 2; ++plane)
                    std::copy_n(ready.data() + plane * length + first - start, keep, trimmed.data() + plane * keep);
                for (const auto value : trimmed)
                    if (!std::isfinite(value)) throw std::runtime_error("Non-finite reconstructed audio; retry --device cpu");
                sink(keep, trimmed.data());
            }
            if (progress) progress(std::min(offset + step, total), total);
        }
    }
private:
    std::vector<float> infer(std::vector<float>& input) {
        auto run = [&] {
            auto memory = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
            auto tensor = Ort::Value::CreateTensor<float>(memory, input.data(), input.size(), input_shape_.data(), input_shape_.size());
            std::vector<float> output(names_.size() * stft_->elements());
            auto result = Ort::Value::CreateTensor<float>(memory, output.data(), output.size(), output_shape_.data(), output_shape_.size());
            const char* inputs[] = {input_name_.c_str()};
            const char* outputs[] = {output_name_.c_str()};
            session_.Run(Ort::RunOptions{nullptr}, inputs, &tensor, 1, outputs, &result, 1);
            for (auto value : output)
                if (!std::isfinite(value)) throw std::runtime_error("Non-finite model prediction; retry --device cpu");
            return output;
        };
        try { return run(); }
        catch (const Ort::Exception& error) {
            if (options_.device != demucs::Device::Auto || device_ == demucs::Device::Cpu) throw;
            std::cerr << "[warn] GPU inference failed: " << error.what() << "; retrying this chunk on CPU\n";
            auto cpu = options_;
            cpu.device = demucs::Device::Cpu;
            session_ = demucs::create_session(env_, model_, cpu, device_);
            return run();
        }
    }
    Ort::Env env_;
    std::string model_;
    demucs::SessionConfig options_;
    demucs::Device device_ = demucs::Device::Cpu;
    Ort::Session session_;
    std::string input_name_, output_name_;
    std::vector<int64_t> input_shape_, output_shape_;
    std::vector<std::string> names_;
    std::unique_ptr<MdxStft> stft_;
};
} // namespace stem
