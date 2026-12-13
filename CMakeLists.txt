cmake_minimum_required(VERSION 3.22)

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

    COPY_PLUGIN_AFTER_BUILD TRUE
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
    PUBLIC
        juce::juce_recommended_config_flags
)



juce_add_console_app(PeakDbTest PRODUCT_NAME "PeakDbTest")
juce_generate_juce_header(PeakDbTest)

target_sources(PeakDbTest PRIVATE Analyzer/peakdb.cpp)
target_link_libraries(PeakDbTest PRIVATE juce::juce_audio_formats ebur128::ebur128)

target_compile_definitions(PeakDbTest PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
)

