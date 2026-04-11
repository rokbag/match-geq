add_library(fft_eq)

target_sources(fft_eq
    PRIVATE
        src/FftEq.cpp
        include/fft_eq/FftEq.hpp
)

target_include_directories(fft_eq
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_link_libraries(fft_eq
    PUBLIC
        eq_core
        juce::juce_dsp
)

# --- Tests ---
add_executable(fft_eq_ut
    test/FftEqTest.cpp
)

target_link_libraries(fft_eq_ut
    PRIVATE
        fft_eq
        GTest::gtest_main
)

include(GoogleTest)
gtest_discover_tests(fft_eq_ut)
add_dependencies(ut fft_eq_ut)
