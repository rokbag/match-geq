add_library(spectrum_analyzer)

target_sources(spectrum_analyzer
    PRIVATE
        src/SpectrumAnalyzer.cpp
        include/spectrum_analyzer/SpectrumData.hpp
        include/spectrum_analyzer/SpectrumAnalyzer.hpp
)

target_include_directories(spectrum_analyzer
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_link_libraries(spectrum_analyzer
    PUBLIC
        juce::juce_dsp
)

# --- Tests ---
add_executable(spectrum_analyzer_ut
    test/SpectrumAnalyzerTest.cpp
)

target_link_libraries(spectrum_analyzer_ut
    PRIVATE
        spectrum_analyzer
        GTest::gtest_main
)

include(GoogleTest)
gtest_discover_tests(spectrum_analyzer_ut)
add_dependencies(ut spectrum_analyzer_ut)
