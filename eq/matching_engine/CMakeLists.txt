add_library(matching_engine)

target_sources(matching_engine
    PRIVATE
        src/BarkSmoother.cpp
        src/PerceptualWeighting.cpp
        src/CorrectionMapper.cpp
        src/MatchingEngine.cpp
        include/matching_engine/BarkSmoother.hpp
        include/matching_engine/PerceptualWeighting.hpp
        include/matching_engine/CorrectionMapper.hpp
        include/matching_engine/MatchingEngine.hpp
)

target_include_directories(matching_engine
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_link_libraries(matching_engine
    PUBLIC
        eq_core
        spectrum_analyzer
)

# --- Tests ---
add_executable(matching_engine_ut
    test/BarkSmootherTest.cpp
    test/PerceptualWeightingTest.cpp
    test/CorrectionMapperTest.cpp
    test/MatchingEngineTest.cpp
)

target_link_libraries(matching_engine_ut
    PRIVATE
        matching_engine
        GTest::gtest_main
)

include(GoogleTest)
gtest_discover_tests(matching_engine_ut)
add_dependencies(ut matching_engine_ut)
