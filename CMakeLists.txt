cmake_minimum_required(VERSION 3.22)

set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
project(Juice VERSION 0.1.0 LANGUAGES C CXX)

add_subdirectory(third_party)

# Download the same JUCE release on every team member's machine.
include(FetchContent)

FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.12
    GIT_SHALLOW TRUE
)

FetchContent_MakeAvailable(JUCE)

# ARA was already enabled in this project; supply its SDK reproducibly.
FetchContent_Declare(juice_ara_sdk
    GIT_REPOSITORY https://github.com/Celemony/ARA_SDK.git
    GIT_TAG e723ce48a917b1ce2d7851c78e468f36b51ea151
    GIT_SUBMODULES ARA_API ARA_Library)
FetchContent_MakeAvailable(juice_ara_sdk)
juce_set_ara_sdk_path("${juice_ara_sdk_SOURCE_DIR}")

add_subdirectory(StemHandler)

add_library(JuiceAnalyzer STATIC Analyzer/ProWav.cpp Analyzer/Track.cpp Analyzer/TrackAnalysis.cpp Analyzer/StemAudioCache.cpp)
target_include_directories(JuiceAnalyzer PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/Analyzer")
target_compile_features(JuiceAnalyzer PUBLIC cxx_std_17)
target_compile_definitions(JuiceAnalyzer PUBLIC JUCE_USE_CURL=0 JUCE_WEB_BROWSER=0)
target_link_libraries(JuiceAnalyzer PUBLIC juce::juce_audio_formats ebur128::ebur128
    juce::juce_recommended_config_flags)
set_target_properties(JuiceAnalyzer PROPERTIES POSITION_INDEPENDENT_CODE ON)

set(PLUGIN_FORMATS VST3 Standalone)

if(APPLE)
    list(APPEND PLUGIN_FORMATS AU)
endif()

juce_add_plugin(Juice
    COMPANY_NAME "CSC475Team"
    BUNDLE_ID "com.csc475team.juice"
    PLUGIN_MANUFACTURER_CODE Csct
    PLUGIN_CODE Jmix
    PRODUCT_NAME "Juice"

    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    IS_ARA_EFFECT TRUE

    # Enable copying below, after the separator resources have been bundled.
    COPY_PLUGIN_AFTER_BUILD FALSE
    FORMATS ${PLUGIN_FORMATS}
)

juce_generate_juce_header(Juice)

target_sources(Juice PRIVATE
    Juice/Source/PluginProcessor.cpp
    Juice/Source/PluginProcessor.h
    Juice/Source/PluginEditor.cpp
    Juice/Source/PluginEditor.h
    Juice/Source/PluginARADocumentController.cpp
    Juice/Source/PluginARADocumentController.h
    Juice/Source/PluginARAPlaybackRenderer.cpp
    Juice/Source/PluginARAPlaybackRenderer.h
    Juice/Source/InputPage.cpp
    Juice/Source/InputPage.h
    Juice/Source/LoudnessPage.cpp
    Juice/Source/LoudnessPage.h
    Juice/Source/FrequencyPage.cpp
    Juice/Source/FrequencyPage.h
    Juice/Source/DynamicsPage.cpp
    Juice/Source/DynamicsPage.h
    Juice/Source/SpectrumAnalyzer.cpp
    Juice/Source/SpectrumAnalyzer.h
    Juice/Source/FrequencyBands.h
)

target_compile_features(Juice PUBLIC cxx_std_17)

target_compile_definitions(Juice PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
)

target_link_libraries(Juice
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
        JuiceAnalyzer
    PUBLIC
        juce::juce_recommended_config_flags
)



if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/Analyzer/peakdb.cpp")
juce_add_console_app(PeakDbTest PRODUCT_NAME "PeakDbTest")
juce_generate_juce_header(PeakDbTest)

target_sources(PeakDbTest PRIVATE Analyzer/peakdb.cpp)
target_link_libraries(PeakDbTest PRIVATE juce::juce_audio_formats ebur128::ebur128 juce::juce_recommended_config_flags)

target_compile_definitions(PeakDbTest PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
)
endif()

include(cmake/PluginResources.cmake)

# Copy only after separator/model resources have been added to the bundle.
option(JUICE_COPY_PLUGIN_AFTER_BUILD "Copy completed plugins to the system plugin folder" ON)
if(JUICE_COPY_PLUGIN_AFTER_BUILD)
    juce_enable_copy_plugin_step(Juice)
endif()

include(CTest)
if(BUILD_TESTING)
    juce_add_console_app(TrackTests PRODUCT_NAME "TrackTests")
    juce_generate_juce_header(TrackTests)
    target_sources(TrackTests PRIVATE Analyzer/tests/TrackTests.cpp Juice/Source/SpectrumAnalyzer.cpp)
    target_include_directories(TrackTests PRIVATE Juice/Source)
    target_link_libraries(TrackTests PRIVATE JuiceAnalyzer juce::juce_dsp)
    add_test(NAME track-comparisons COMMAND TrackTests)
    add_test(NAME track-resource-runtime COMMAND TrackTests --resources)
    if(TARGET stem-dsp-test)
        add_dependencies(TrackTests stem-dsp-test demucs_dsp_test)
    endif()
    juice_bundle_resources(TrackTests)
endif()

