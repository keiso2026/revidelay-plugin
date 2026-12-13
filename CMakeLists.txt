# ReviDelay (keiso) - 3-tap vocal delay. Plugin code RVDL,
# manufacturer code Keis, bundle ID com.keiso.ReviDelay
# (identifiers: once shipped, never change them).
cmake_minimum_required(VERSION 3.22)
# Deployment target MUST be set before project() (standing rule).
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Minimum macOS version")
project(ReviDelay VERSION 1.0.0)
include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.10 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)
juce_add_plugin(ReviDelay
    COMPANY_NAME "keiso"
    COMPANY_COPYRIGHT "Copyright (c) 2026 keiso"
    BUNDLE_ID "com.keiso.ReviDelay"
    PLUGIN_MANUFACTURER_CODE Keis
    PLUGIN_CODE RVDL
    FORMATS VST3 AU Standalone
    PRODUCT_NAME "ReviDelay"
    DESCRIPTION "Three-tap vocal delay with tempo sync, ducking and modulation, designed for send use"
    # Effect default. For an instrument set IS_SYNTH TRUE and
    # NEEDS_MIDI_INPUT TRUE instead.
    IS_SYNTH FALSE NEEDS_MIDI_INPUT FALSE NEEDS_MIDI_OUTPUT FALSE IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx Delay
    AU_MAIN_TYPE kAudioUnitType_Effect)
juce_generate_juce_header(ReviDelay)
target_sources(ReviDelay PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/ParameterSnapshot.h Source/PluginDSP.h)
target_compile_definitions(ReviDelay PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(ReviDelay PRIVATE juce::juce_audio_utils juce::juce_audio_processors juce::juce_dsp juce::juce_gui_basics PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

# Headless DSP test harness (Linux local check). Build with
# -DREVIDELAY_BUILD_TESTS=ON and run the produced console app.
option(REVIDELAY_BUILD_TESTS "Build the DSP test harness" OFF)
if(REVIDELAY_BUILD_TESTS)
    juce_add_console_app(ReviDelayTest PRODUCT_NAME "ReviDelayTest" VERSION 1.0.0)
    juce_generate_juce_header(ReviDelayTest)
    target_sources(ReviDelayTest PRIVATE Test/TestMain.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/ParameterSnapshot.h Source/PluginDSP.h)
    target_compile_definitions(ReviDelayTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JucePlugin_Name="ReviDelay" JucePlugin_Desc="Three-tap vocal delay with tempo sync, ducking and modulation, designed for send use" JucePlugin_Manufacturer="keiso" JucePlugin_ManufacturerCode=0x4b656973 JucePlugin_PluginCode=0x5256444C JucePlugin_VersionString="1.0.0")
    target_link_libraries(ReviDelayTest PRIVATE juce::juce_audio_utils juce::juce_audio_processors juce::juce_dsp juce::juce_gui_basics PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
endif()

# UI capture tool (Linux local check): renders the editor without a
# window frame to ui-capture.png in the project folder. Build with
# -DREVIDELAY_BUILD_CAPTURE=ON, run the console app from the
# project folder, then LOOK at the PNG for overflow / overlap /
# clipped labels (standing rule, 2026-12-07).
option(REVIDELAY_BUILD_CAPTURE "Build the UI capture tool" OFF)
if(REVIDELAY_BUILD_CAPTURE)
    juce_add_console_app(ReviDelayCapture PRODUCT_NAME "ReviDelayCapture" VERSION 1.0.0)
    juce_generate_juce_header(ReviDelayCapture)
    target_sources(ReviDelayCapture PRIVATE Tools/CaptureMain.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/ParameterSnapshot.h Source/PluginDSP.h)
    target_compile_definitions(ReviDelayCapture PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JucePlugin_Name="ReviDelay" JucePlugin_Desc="Three-tap vocal delay with tempo sync, ducking and modulation, designed for send use" JucePlugin_Manufacturer="keiso" JucePlugin_ManufacturerCode=0x4b656973 JucePlugin_PluginCode=0x5256444C JucePlugin_VersionString="1.0.0")
    target_link_libraries(ReviDelayCapture PRIVATE juce::juce_audio_utils juce::juce_audio_processors juce::juce_dsp juce::juce_gui_basics PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
endif()
