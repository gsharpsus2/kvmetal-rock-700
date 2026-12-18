cmake_minimum_required(VERSION 3.22)
project(KVMetalRock700 VERSION 0.2.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# Static MSVC runtime: the VST3 and the app run without the VC++ redistributable.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

option(ROCK700_BUILD_TESTS "Build the standalone DSP test" ON)

# ---- DSP tests (no JUCE needed) ----
if(ROCK700_BUILD_TESTS)
    add_executable(rock700_dsp_tests tests/test_dsp.cpp)
    target_include_directories(rock700_dsp_tests PRIVATE src)
endif()

# ---- VST3 + Standalone plugin (JUCE 8) ----
add_subdirectory(externals/JUCE)

juce_add_plugin(KVMetalRock700
    COMPANY_NAME "KVMetal"
    PLUGIN_MANUFACTURER_CODE Locl
    PLUGIN_CODE Rcp7
    FORMATS VST3 Standalone
    PRODUCT_NAME "KVMetal Rock 700"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE)

juce_generate_juce_header(KVMetalRock700)

target_sources(KVMetalRock700 PRIVATE
    src/plugin/CabinetIR.cpp
    src/plugin/PluginProcessor.cpp
    src/plugin/PluginEditor.cpp)

target_include_directories(KVMetalRock700 PRIVATE src)

target_compile_definitions(KVMetalRock700 PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(KVMetalRock700 PRIVATE
    juce::juce_audio_basics
    juce::juce_audio_devices
    juce::juce_audio_processors
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_gui_basics
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags)

if(ROCK700_BUILD_TESTS)
    enable_testing()
    add_test(NAME dsp COMMAND rock700_dsp_tests)
    add_executable(rock700_processor_tests tests/test_processor.cpp)
    target_link_libraries(rock700_processor_tests PRIVATE KVMetalRock700 juce::juce_recommended_config_flags)
    target_include_directories(rock700_processor_tests PRIVATE
        $<TARGET_PROPERTY:KVMetalRock700,INCLUDE_DIRECTORIES>)
    target_compile_definitions(rock700_processor_tests PRIVATE
        $<TARGET_PROPERTY:KVMetalRock700,COMPILE_DEFINITIONS>)
    add_test(NAME processor COMMAND rock700_processor_tests)
endif()
