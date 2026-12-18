cmake_minimum_required(VERSION 3.22)

project(Tonal VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

add_subdirectory(JUCE)

juce_add_binary_data(TonalBinaryData
    SOURCES
        Resources/fonts/Inter-Regular.ttf
        Resources/fonts/Inter-Medium.ttf
        Resources/fonts/Inter-SemiBold.ttf
        Resources/fonts/Inter-Bold.ttf)

juce_add_plugin(Tonal
    COMPANY_NAME "Tonal Audio"
    COMPANY_WEBSITE ""
    BUNDLE_ID "audio.tonal.pitchcorrector"
    PLUGIN_MANUFACTURER_CODE Tnla
    PLUGIN_CODE Tnl1
    FORMATS VST3 Standalone
    PRODUCT_NAME "Tonal"
    DESCRIPTION "Real-time pitch correction"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Fx Pitch Shift
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(Tonal PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_include_directories(Tonal PRIVATE Source)

target_compile_definitions(Tonal PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(Tonal
    PRIVATE
        TonalBinaryData
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

# ---------------------------------------------------------------------------
# Offline DSP test harness (renders synthetic vocals through the engine and
# measures the resulting pitch accuracy)
juce_add_console_app(TonalOfflineTest PRODUCT_NAME "TonalOfflineTest")
target_sources(TonalOfflineTest PRIVATE Tests/OfflineTest.cpp)
target_include_directories(TonalOfflineTest PRIVATE Source)
target_compile_definitions(TonalOfflineTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(TonalOfflineTest PRIVATE
    juce::juce_audio_formats juce::juce_dsp
    juce::juce_recommended_config_flags)

# Editor snapshot tool (renders the GUI to PNG for review)
juce_add_gui_app(TonalSnapshot PRODUCT_NAME "TonalSnapshot")
target_sources(TonalSnapshot PRIVATE Tests/Snapshot.cpp)
target_include_directories(TonalSnapshot PRIVATE Source $<TARGET_PROPERTY:Tonal,INCLUDE_DIRECTORIES>)
target_compile_definitions(TonalSnapshot PRIVATE $<TARGET_PROPERTY:Tonal,COMPILE_DEFINITIONS> JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP=1)
target_link_libraries(TonalSnapshot PRIVATE Tonal juce::juce_recommended_config_flags)
