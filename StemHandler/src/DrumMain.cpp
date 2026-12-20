#include <chrono>
#include <cstdio>
#include <filesystem>
#include <iostream>
#include <memory>
#include "demucs/resample.hpp"
#include "stem/DrumSeparator.h"
#include "stem/Arguments.h"
/*
 * Command line tool that reads options, loads audio, writes output WAVs,
 * and reports separation progress.
 */
namespace fs = std::filesystem;
namespace {
void help() {
    std::puts(
        "drumsep-onnx INPUT.wav [-m MODEL.onnx] [-o DIRECTORY]\n"
        "  -d, --device auto|cpu|directml|coreml|cuda  (default auto, GPU preferred)\n"
        "  --device-id N     DirectML adapter index (default high-performance GPU)\n"
        "  --overlap N       Overlap factor, 1..8 (default 4; 2 reduces inference work)\n"
        "  --limit SECONDS   Process only the first SECONDS of the input\n"
        "  --threads N       CPU inference threads (default runtime choice)\n"
        "  --profile PREFIX  Write ONNX Runtime operator/provider profiling JSON\n"
        "  --verbose         Enable ONNX Runtime information logs\n"
        "  --inspect         Load and describe the model without audio inference\n"
        "  --devices         List compiled backends (hardware is checked on model load)\n"
        "Outputs are 44.1 kHz stereo float WAVs with relative gains preserved.\n"
        "Existing output stems are never overwritten; choose a new directory.");
}
struct PartialFiles {
    fs::path directory;
    std::vector<fs::path> files;
    ~PartialFiles() {
        std::error_code ignored;
        for (const auto& file : files) fs::remove(file, ignored);
        if (!directory.empty()) fs::remove(directory, ignored);
    }
};
}
int drum_main(int argc, char** argv) {
    try {
        demucs::SessionConfig config;
        std::string input, output, model;
        bool inspect = false;
        int overlap = 4;
        double limit = 0;
        const auto next = [&](int& i) -> std::string {
            if (++i >= argc) throw std::runtime_error("Missing option value");
            return argv[i];
        };
        if (argc == 1) { help(); return 0; }
        for (int i = 1; i < argc; ++i) {
            const std::string arg = argv[i];
            if (arg == "--help" || arg == "-h") { help(); return 0; }
            else if (arg == "--devices") {
                for (auto device : demucs::available_devices()) std::puts(demucs::device_name(device));
                return 0;
            }
            else if (arg == "-m" || arg == "--model") model = next(i);
            else if (arg == "-o" || arg == "--out") output = next(i);
            else if (arg == "-d" || arg == "--device") {
                if (!demucs::parse_device(next(i), config.device)) throw std::runtime_error("Unknown device");
            }
            else if (arg == "--device-id") {
                config.device_id = std::stoi(next(i));
                if (config.device_id < 0) throw std::runtime_error("Device ID must be non-negative");
            }
            else if (arg == "--overlap") overlap = std::stoi(next(i));
            else if (arg == "--limit") {
                limit = std::stod(next(i));
                if (!std::isfinite(limit) || limit <= 0) throw std::runtime_error("Limit must be positive seconds");
            }
            else if (arg == "--threads") {
                config.threads = std::stoi(next(i));
                if (config.threads < 1) throw std::runtime_error("Thread count must be positive");
            }
            else if (arg == "--profile") config.profile = next(i);
            else if (arg == "--verbose") config.verbose = true;
            else if (arg == "--inspect") inspect = true;
            else if (!arg.empty() && arg[0] == '-') throw std::runtime_error("Unknown option: " + arg);
            else if (input.empty()) input = arg;
            else throw std::runtime_error("Only one input WAV may be specified");
        }
        if (overlap < 1 || overlap > 8) throw std::runtime_error("Overlap must be an integer from 1 to 8");
        if (!inspect && (input.empty() || !fs::is_regular_file(fs::u8path(input))))
            throw std::runtime_error("Input WAV not found: " + input);
        if (model.empty()) {
            const auto local = fs::path("models") / "mdx23c_drumsep.onnx";
            model = fs::exists(local) ? local.u8string() : (fs::path(STEM_MODEL_DIR) / "mdx23c_drumsep.onnx").u8string();
        }
        if (!fs::is_regular_file(fs::u8path(model)))
            throw std::runtime_error("Drum model missing. Run: cmake --build build --target stem-models (from StemHandler), or supply -m MODEL.onnx");
        stem::DrumSeparator separator(model, config);
        separator.describe();
        if (inspect) return 0;
        const auto out = output.empty() ? fs::u8path(input).parent_path() / fs::u8path(input).stem() / "drum_stems" : fs::u8path(output);
        for (const auto& name : separator.names())
            if (fs::exists(out / (name + ".wav")))
                throw std::runtime_error("Output already exists: " + (out / (name + ".wav")).u8string() + "; choose another -o directory");
        auto audio = demucs::audio::load(input, 44100, 2);
        if (limit > 0 && limit < static_cast<double>(audio.frames) / 44100) {
            const auto keep = static_cast<std::int64_t>(limit * 44100);
            std::vector<float> trimmed(static_cast<std::size_t>(keep) * 2);
            for (int c = 0; c < 2; ++c) std::copy_n(audio.channel(c), keep, trimmed.data() + c * keep);
            audio.frames = keep;
            audio.samples = std::move(trimmed);
        }
        if (audio.frames == 0) throw std::runtime_error("The selected input is empty");
        // Standard WAV uses 32-bit sizes. Avoid writing a corrupt RIFF file.
        if (audio.frames > (static_cast<std::int64_t>(UINT32_MAX) - 36) / 8)
            throw std::runtime_error("Input is too long for standard stereo float WAV output; select a shorter section");
        for (auto value : audio.samples)
            if (!std::isfinite(value)) throw std::runtime_error("Input contains non-finite audio samples");
        fs::create_directories(out);
        PartialFiles partial;
        partial.directory = out / (".drumsep-partial-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        if (!fs::create_directory(partial.directory)) throw std::runtime_error("Cannot create temporary output directory");
        std::vector<std::unique_ptr<demucs::audio::WavWriter>> writers;
        for (const auto& name : separator.names()) {
            partial.files.push_back(partial.directory / (name + ".wav"));
            writers.push_back(std::make_unique<demucs::audio::WavWriter>(partial.files.back().u8string(), 44100, 2,
                demucs::audio::SampleFormat::Float32));
        }
        const auto started = std::chrono::steady_clock::now();
        std::cout << "[i] " << audio.frames / 44100.0 << " seconds; overlap factor " << overlap << '\n';
        separator.separate(audio.samples.data(), audio.frames, overlap,
            [&](std::int64_t count, const float* stems) {
                for (std::size_t s = 0; s < writers.size(); ++s) writers[s]->write(stems + s * 2 * count, count, count);
            },
            [&](std::int64_t done, std::int64_t total) {
                const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
                std::printf("\r[i] %.1f%%, %.1fs elapsed", 100.0 * done / total, seconds);
                std::fflush(stdout);
            });
        for (std::size_t s = 0; s < writers.size(); ++s) {
            writers[s]->close();
            if (writers[s]->frames() != audio.frames || fs::file_size(partial.files[s]) != 44 + static_cast<std::uint64_t>(audio.frames) * 8)
                throw std::runtime_error("Output length mismatch or disk write failure");
        }
        for (std::size_t s = 0; s < writers.size(); ++s) fs::rename(partial.files[s], out / (separator.names()[s] + ".wav"));
        std::cout << "\n[i] Done using " << demucs::device_name(separator.device()) << ": " << out.u8string() << '\n';
        return 0;
    } catch (const std::exception& error) { std::cerr << "\nerror: " << error.what() << '\n'; return 1; }
}
STEM_MAIN(drum_main)
