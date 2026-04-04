add_library(file_loader)

target_sources(file_loader
    PRIVATE
        src/AudioFileLoader.cpp
        include/file_loader/AudioFileLoader.hpp
)

target_include_directories(file_loader
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_link_libraries(file_loader
    PUBLIC
        juce::juce_audio_formats
        juce::juce_dsp
)

# --- Tests ---
add_executable(file_loader_ut
    test/AudioFileLoaderTest.cpp
)

target_link_libraries(file_loader_ut
    PRIVATE
        file_loader
        GTest::gtest_main
)

include(GoogleTest)
gtest_discover_tests(file_loader_ut)
add_dependencies(ut file_loader_ut)
