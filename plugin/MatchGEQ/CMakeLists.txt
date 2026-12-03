juce_add_plugin(MatchGEQ
    PRODUCT_NAME "MatchGEQ"
    COMPANY_NAME "Scibi"
    BUNDLE_ID "com.rokbag.MatchGEQ"
    PLUGIN_MANUFACTURER_CODE Rokb
    PLUGIN_CODE Mgeq
    FORMATS VST3 AU Standalone
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
)

target_sources(MatchGEQ
    PRIVATE
        PluginProcessor.hpp
        PluginProcessor.cpp
        HostParameterModel.hpp
        HostParameterModel.cpp
        PluginState.hpp
        PluginState.cpp
        PluginEditorWrapper.hpp
        PluginEditorWrapper.cpp
)

target_include_directories(MatchGEQ
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(MatchGEQ
    PRIVATE
        eq_core
        fft_eq
        spectrum_analyzer
        matching_engine
        file_loader
        audio_capture
        gui
        juce::juce_audio_processors
        juce::juce_audio_utils
        juce::juce_gui_basics
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)

target_compile_definitions(MatchGEQ
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0
)

add_executable(MatchGEQ_processor_ut
    test/PluginProcessorTest.cpp
)

target_include_directories(MatchGEQ_processor_ut
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(MatchGEQ_processor_ut
    PRIVATE
        MatchGEQ
        eq_core
        fft_eq
        spectrum_analyzer
        matching_engine
        file_loader
        audio_capture
        juce::juce_audio_processors
        GTest::gtest_main
)

include(GoogleTest)
gtest_discover_tests(MatchGEQ_processor_ut)
add_dependencies(ut MatchGEQ_processor_ut)
