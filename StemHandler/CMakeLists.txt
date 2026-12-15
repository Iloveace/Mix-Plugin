cmake_minimum_required(VERSION 3.22)

project(JuiceStemHandler LANGUAGES CXX)

set(_vendor "${CMAKE_CURRENT_SOURCE_DIR}/../third_party/demucs-onnx/cpp")
if(NOT EXISTS "${_vendor}/CMakeLists.txt")
    message(FATAL_ERROR "Demucs submodule is missing. Run: git submodule update --init --recursive")
endif()

include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/OnnxRuntime.cmake")
add_subdirectory("${_vendor}" demucs)

# Keep finite-value validation meaningful: -ffast-math can optimize isfinite()
# checks away. The neural network itself still uses ORT's optimized kernels.
get_target_property(_dsp_options demucs_onnx INTERFACE_COMPILE_OPTIONS)
list(REMOVE_ITEM _dsp_options -ffast-math /fp:fast)
set_property(TARGET demucs_onnx PROPERTY INTERFACE_COMPILE_OPTIONS "${_dsp_options}")

# Build-tree adapters keep vendor sources untouched. Use filesystem UTF-8 paths
# for WAV I/O and a shared project-owned session implementation for both tools.
set(_generated "${CMAKE_CURRENT_BINARY_DIR}/generated")
file(MAKE_DIRECTORY "${_generated}/demucs")
file(READ "${_vendor}/include/demucs/audio_file.hpp" _audio)
string(REPLACE "#include <fstream>" "#include <fstream>\n#include <filesystem>" _audio "${_audio}")
string(REPLACE "file(path, std::ios::binary)" "file(std::filesystem::u8path(path), std::ios::binary)" _audio "${_audio}")
string(REPLACE "file_.open(path," "file_.open(std::filesystem::u8path(path)," _audio "${_audio}")
string(REPLACE "patch(path_," "patch(std::filesystem::u8path(path_)," _audio "${_audio}")
file(CONFIGURE OUTPUT "${_generated}/demucs/audio_file.hpp" CONTENT "${_audio}" @ONLY NEWLINE_STYLE UNIX)
file(READ "${_vendor}/include/demucs/model_config.hpp" _model_config)
string(REPLACE "#include <fstream>" "#include <fstream>\n#include <filesystem>" _model_config "${_model_config}")
string(REPLACE "file(path" "file(std::filesystem::u8path(path)" _model_config "${_model_config}")
file(CONFIGURE OUTPUT "${_generated}/demucs/model_config.hpp" CONTENT "${_model_config}" @ONLY NEWLINE_STYLE UNIX)
file(READ "${_vendor}/include/demucs/separator.hpp" _separator)
# A conservative GPU batch fits laptop GPUs; users can explicitly pass -b.
string(REPLACE ": (device_ == Device::Cpu ? 1 : 4);" ": 1;" _separator "${_separator}")
string(REPLACE "            infer(current);" [=[
            try { infer(current); }
            catch (const Ort::Exception& error) {
                if (options_.session.device != Device::Auto || device_ == Device::Cpu) throw;
                std::fprintf(stderr, "[warn] GPU inference failed: %s; retrying this chunk on CPU\n", error.what());
                auto cpu = options_.session;
                cpu.device = Device::Cpu;
                sessions_.clear();
                for (const auto& member : bundle_.members)
                    sessions_.push_back(create_session(env_, member.path, cpu, device_));
                infer(current);
            }
]=] _separator "${_separator}")
file(CONFIGURE OUTPUT "${_generated}/demucs/separator.hpp" CONTENT "${_separator}" @ONLY NEWLINE_STYLE UNIX)
target_include_directories(demucs_onnx BEFORE INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/include" "${_generated}")
if(STEM_WITH_DML)
    target_compile_definitions(demucs_onnx INTERFACE STEM_WITH_DML NOMINMAX WIN32_LEAN_AND_MEAN)
endif()
if(STEM_WITH_COREML)
    target_compile_definitions(demucs_onnx INTERFACE STEM_WITH_COREML)
endif()

# Add wide Windows command-line handling and UTF-8 filesystem paths to Demucs.
file(READ "${_vendor}/src/main.cpp" _cli)
string(REPLACE "int main(" "int demucs_main(" _cli "${_cli}")
string(REPLACE "fs::path(args.out)" "fs::u8path(args.out)" _cli "${_cli}")
string(REPLACE "fs::path(input)" "fs::u8path(input)" _cli "${_cli}")
string(REPLACE "fs::path given(spec)" "fs::path given = fs::u8path(spec)" _cli "${_cli}")
string(REPLACE ".string()" ".u8string()" _cli "${_cli}")
string(REPLACE "    bool list_devices = false;" "    bool inspect = false;\n    bool list_devices = false;" _cli "${_cli}")
string(REPLACE "        else if (arg == \"--devices\")" "        else if (arg == \"--inspect\") args.inspect = true;\n        else if (arg == \"--devices\")" _cli "${_cli}")
string(REPLACE "    if (args.bench > 0.0) return" "    if (args.inspect) return 0;\n    if (args.bench > 0.0) return" _cli "${_cli}")
string(REPLACE "        else if (arg == \"--fp16\")" "        else if (arg == \"--profile\") args.options.session.profile = need(i, \"--profile\");\n        else if (arg == \"--fp16\")" _cli "${_cli}")
file(CONFIGURE OUTPUT "${_generated}/DemucsCli.cpp" CONTENT "${_cli}\n#include \"stem/Arguments.h\"\nSTEM_MAIN(demucs_main)\n" @ONLY NEWLINE_STYLE UNIX)
set_property(TARGET demucs-onnx PROPERTY SOURCES "${_generated}/DemucsCli.cpp")

add_executable(drumsep-onnx src/DrumMain.cpp)
target_compile_definitions(drumsep-onnx PRIVATE STEM_MODEL_DIR="${CMAKE_CURRENT_SOURCE_DIR}/models")
target_link_libraries(drumsep-onnx PRIVATE demucs_onnx ONNXRuntime::ONNXRuntime)
foreach(_runtime IN LISTS ONNXRuntime_SHARED_LIBS)
    add_custom_command(TARGET drumsep-onnx POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${_runtime}" "$<TARGET_FILE_DIR:drumsep-onnx>")
endforeach()
if(APPLE)
    # The packaged runtime dylibs sit beside the helpers, not in a build-tree SDK.
    set_target_properties(drumsep-onnx demucs-onnx PROPERTIES
        BUILD_WITH_INSTALL_RPATH TRUE INSTALL_RPATH "@loader_path")
endif()

# Expose the full runtime set to the parent plugin's packaging step.
set_property(TARGET demucs-onnx PROPERTY JUICE_RUNTIME_FILES "${ONNXRuntime_SHARED_LIBS}")

add_custom_target(stem-models
    COMMAND ${CMAKE_COMMAND} "-DDESTINATION=${CMAKE_CURRENT_SOURCE_DIR}/models"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/DownloadDrumModel.cmake"
    COMMENT "Download and verify the MDX23C drum separation model (438 MB)")

if(DEMUCS_BUILD_TESTS)
    enable_testing()
    add_executable(stem-dsp-test src/TestMdxStft.cpp)
    target_link_libraries(stem-dsp-test PRIVATE demucs_onnx)
    add_test(NAME mdx-stft COMMAND stem-dsp-test)
endif()

if(MSVC)
    # The wrapper uses exceptions for invalid files and inference failures.
    target_compile_options(demucs_onnx INTERFACE /EHsc)
endif()

# Upstream otherwise quietly builds only the DSP test when the runtime is absent.
if(NOT TARGET demucs-onnx)
    message(FATAL_ERROR "ONNX Runtime was not usable. ONNXRUNTIME_ROOT must contain include/ and lib/.")
endif()
