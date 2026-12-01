cmake_minimum_required(VERSION 3.22)
project(KickControl VERSION 0.2.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.15
    GIT_SHALLOW    ON)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(KickControl
    COMPANY_NAME                "Aymane"
    PLUGIN_MANUFACTURER_CODE    Aymn
    PLUGIN_CODE                 Kick
    FORMATS                     VST3 Standalone
    PRODUCT_NAME                "Kick Control"
    IS_SYNTH                    TRUE
    NEEDS_MIDI_INPUT            TRUE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD     FALSE
    VST3_CATEGORIES             Instrument Drum)

# same look as Squelch: fonts, lit backgrounds and knob bodies for the three themes
juce_add_binary_data(KickControlData SOURCES
    Resources/PlexMono-500.ttf
    Resources/PlexMono-700.ttf
    Resources/DotGothic16.ttf
    Resources/Fredoka-600.ttf
    Resources/Fredoka-700.ttf
    Resources/Manrope-800.ttf
    Resources/bg_phosphor.jpg
    Resources/bg_matrix.jpg
    Resources/bg_kawaii.jpg
    Resources/knob_phosphor_46.png
    Resources/knob_phosphor_56.png
    Resources/knob_phosphor_76.png
    Resources/knob_matrix_46.png
    Resources/knob_matrix_56.png
    Resources/knob_matrix_76.png
    Resources/knob_kawaii_46.png
    Resources/knob_kawaii_56.png
    Resources/knob_kawaii_76.png)

target_sources(KickControl PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(KickControl PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(KickControl
    PRIVATE
        KickControlData
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Developer tool (off by default): renders the interface to PNG files without opening a window.
option(KC_TOOLS "Build the screenshot tool" OFF)
if(KC_TOOLS)
    juce_add_console_app(KickShots PRODUCT_NAME "KickShots")
    target_sources(KickShots PRIVATE tools/screenshot.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
    target_include_directories(KickShots PRIVATE Source)
    target_compile_definitions(KickShots PRIVATE
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_ALSA=0 JUCE_JACK=0
        JucePlugin_Name="Kick Control" JucePlugin_IsSynth=1 JucePlugin_WantsMidiInput=1
        JucePlugin_ProducesMidiOutput=0 JucePlugin_IsMidiEffect=0)
    target_link_libraries(KickShots PRIVATE KickControlData juce::juce_audio_utils
        juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
endif()
