// Project-owned session adapter shared by Demucs and MDX23C.
// The public types match demucs-onnx's session.hpp; upstream remains unmodified.
#pragma once
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <vector>
#include <onnxruntime_cxx_api.h>
#ifdef STEM_WITH_DML
#include <dml_provider_factory.h>
#endif

namespace demucs {
enum class Device { Auto, Cpu, Cuda, TensorRT, DirectML, CoreML, Rocm };
inline const char* device_name(Device d) {
    switch (d) {
        case Device::Auto: return "auto";
        case Device::Cuda: return "cuda";
        case Device::TensorRT: return "tensorrt";
        case Device::DirectML: return "directml";
        case Device::CoreML: return "coreml";
        case Device::Rocm: return "rocm";
        default: return "cpu";
    }
}
inline bool parse_device(const std::string& text, Device& d) {
    for (auto candidate : {Device::Auto, Device::Cpu, Device::Cuda, Device::TensorRT,
                           Device::DirectML, Device::CoreML, Device::Rocm})
        if (text == device_name(candidate)) { d = candidate; return true; }
    if (text == "dml") { d = Device::DirectML; return true; }
    return false;
}
inline std::vector<Device> available_devices() {
    const auto providers = Ort::GetAvailableProviders();
    const auto has = [&](const char* name) {
        return std::find(providers.begin(), providers.end(), name) != providers.end();
    };
    std::vector<Device> devices;
#ifdef STEM_WITH_DML
    if (has("DmlExecutionProvider")) devices.push_back(Device::DirectML);
#endif
#ifdef STEM_WITH_COREML
    if (has("CoreMLExecutionProvider")) devices.push_back(Device::CoreML);
#endif
    if (has("CUDAExecutionProvider")) devices.push_back(Device::Cuda);
    devices.push_back(Device::Cpu);
    return devices;
}
struct SessionConfig {
    Device device = Device::Auto;
    int device_id = -1; // -1 selects the high-performance DirectML GPU.
    int threads = 0;
    bool fp16 = false;
    std::string cache_dir;
    bool verbose = false;
    std::string profile;
};
inline Ort::Session create_session(const Ort::Env& env, const std::string& model_path,
                                   const SessionConfig& config, Device& chosen) {
    const auto open = [&](Device device) {
        Ort::SessionOptions options;
        options.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);
        options.SetExecutionMode(ORT_SEQUENTIAL);
        options.SetInterOpNumThreads(1);
        options.SetIntraOpNumThreads(config.threads > 0 ? config.threads : 0);
        if (config.verbose) options.SetLogSeverityLevel(ORT_LOGGING_LEVEL_INFO);
        if (!config.profile.empty()) options.EnableProfiling(std::filesystem::u8path(config.profile).c_str());
        switch (device) {
#ifdef STEM_WITH_DML
            case Device::DirectML: {
                options.DisableMemPattern();
                const OrtDmlApi* api = nullptr;
                Ort::ThrowOnError(Ort::GetApi().GetExecutionProviderApi(
                    "DML", ORT_API_VERSION, reinterpret_cast<const void**>(&api)));
                if (config.device_id >= 0) {
                    Ort::ThrowOnError(api->SessionOptionsAppendExecutionProvider_DML(options, config.device_id));
                } else {
                    OrtDmlDeviceOptions gpu{OrtDmlPerformancePreference::HighPerformance, OrtDmlDeviceFilter::Gpu};
                    Ort::ThrowOnError(api->SessionOptionsAppendExecutionProvider_DML2(options, &gpu));
                }
                break;
            }
#endif
#ifdef STEM_WITH_COREML
            case Device::CoreML:
                options.AppendExecutionProvider("CoreML", {{"MLComputeUnits", "CPUAndGPU"},
                    {"ModelFormat", "MLProgram"}});
                break;
#endif
            case Device::Cuda: {
                OrtCUDAProviderOptions cuda{};
                cuda.device_id = std::max(0, config.device_id);
                cuda.cudnn_conv_algo_search = OrtCudnnConvAlgoSearchHeuristic;
                options.AppendExecutionProvider_CUDA(cuda);
                break;
            }
            case Device::Cpu: break;
            default: throw std::runtime_error("Requested backend is not enabled in this build");
        }
        return Ort::Session(env, std::filesystem::u8path(model_path).c_str(), options);
    };
    if (config.device != Device::Auto) {
        chosen = config.device;
        return open(chosen); // Explicit requests fail visibly instead of silently changing device.
    }
    for (const auto device : available_devices()) {
        try {
            auto session = open(device);
            chosen = device;
            std::fprintf(stderr, "[i] backend preference: %s (unsupported operations may use CPU)\n", device_name(device));
            return session;
        } catch (const Ort::Exception& error) {
            if (device == Device::Cpu) throw;
            std::fprintf(stderr, "[warn] %s initialization failed: %s; trying CPU fallback\n",
                         device_name(device), error.what());
        }
    }
    throw std::runtime_error("No usable inference backend");
}
} // namespace demucs
