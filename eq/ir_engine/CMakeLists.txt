add_library(ir_engine)

target_sources(ir_engine
    PRIVATE
        src/IrGenerator.cpp
        include/ir_engine/IrGenerator.hpp
)

target_include_directories(ir_engine
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_link_libraries(ir_engine
    PUBLIC
        eq_core
        juce::juce_dsp
)

# --- Tests ---
add_executable(ir_engine_ut
    test/IrGeneratorTest.cpp
)

target_link_libraries(ir_engine_ut
    PRIVATE
        ir_engine
        GTest::gtest_main
)

include(GoogleTest)
gtest_discover_tests(ir_engine_ut)
add_dependencies(ut ir_engine_ut)
