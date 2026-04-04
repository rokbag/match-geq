add_library(convolver)

target_sources(convolver
    PRIVATE
        src/Convolver.cpp
        include/convolver/Convolver.hpp
)

target_include_directories(convolver
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_link_libraries(convolver
    PUBLIC
        juce::juce_dsp
)

# --- Tests ---
add_executable(convolver_ut
    test/ConvolverTest.cpp
)

target_link_libraries(convolver_ut
    PRIVATE
        convolver
        GTest::gtest_main
)

include(GoogleTest)
gtest_discover_tests(convolver_ut)
add_dependencies(ut convolver_ut)
