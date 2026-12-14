cmake_minimum_required(VERSION 3.22)

project(HD6Saturator VERSION 1.0.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# macOS: build a universal binary (Apple Silicon + Intel)
if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "" FORCE)
    if(NOT CMAKE_OSX_ARCHITECTURES)
        set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
    endif()
endif()

# Windows: static runtime so the plugin works without the VC++ redistributable
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

# --- JUCE ---------------------------------------------------------------
# Uses a local JUCE folder if present (./JUCE), otherwise downloads it.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/JUCE/CMakeLists.txt")
    add_subdirectory(JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.4
        GIT_SHALLOW ON)
    FetchContent_MakeAvailable(JUCE)
endif()

set(HD6_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND HD6_FORMATS AU)
endif()

set(HD6_EXTRA_ARGS "")
if(CMAKE_CROSSCOMPILING)
    # the VST3 manifest helper can't run on the build machine when cross-compiling
    list(APPEND HD6_EXTRA_ARGS VST3_AUTO_MANIFEST FALSE)
endif()

juce_add_plugin(HD6Saturator
    ${HD6_EXTRA_ARGS}
    COMPANY_NAME "Vintage Lab"
    COMPANY_WEBSITE ""
    BUNDLE_ID "com.vintagelab.hd6saturator"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE Vlab
    PLUGIN_CODE Hd6s
    FORMATS ${HD6_FORMATS}
    VST3_CATEGORIES Fx Distortion
    AU_MAIN_TYPE kAudioUnitType_Effect
    PRODUCT_NAME "HD-6 Saturator")

juce_add_binary_data(HD6BinaryData SOURCES
    Resources/panel.jpg
    Resources/knob_hdrive.png Resources/knob_tape.png Resources/knob_trans.png
    Resources/knob_tube.png Resources/knob_dist.png Resources/knob_doubler.png
    Resources/knob_low.png Resources/knob_mid.png Resources/knob_high.png Resources/knob_output.png)

target_sources(HD6Saturator PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_include_directories(HD6Saturator PRIVATE Source)

target_compile_definitions(HD6Saturator PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(HD6Saturator
    PRIVATE
        HD6BinaryData
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Optional offline test tool (renders UI snapshot + runs DSP sanity test)
option(HD6_BUILD_TESTS "Build offline test tool" OFF)
if(HD6_BUILD_TESTS)
    juce_add_console_app(HD6Test PRODUCT_NAME "HD6Test")
    target_sources(HD6Test PRIVATE Tests/TestMain.cpp
        Source/PluginProcessor.cpp Source/PluginEditor.cpp)
    target_include_directories(HD6Test PRIVATE Source)
    target_compile_definitions(HD6Test PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 HD6_TEST_BUILD=1 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(HD6Test PRIVATE HD6BinaryData
        juce::juce_audio_utils juce::juce_dsp juce::juce_gui_basics
        juce::juce_recommended_config_flags)
endif()
