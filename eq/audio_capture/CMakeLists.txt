add_library(audio_capture)

target_sources(audio_capture
    PRIVATE
        src/AudioCapture.cpp
        include/audio_capture/AudioCapture.hpp
)

target_include_directories(audio_capture
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

# --- Tests ---
add_executable(audio_capture_ut
    test/AudioCaptureTest.cpp
)

target_link_libraries(audio_capture_ut
    PRIVATE
        audio_capture
        GTest::gtest_main
)

include(GoogleTest)
gtest_discover_tests(audio_capture_ut)
add_dependencies(ut audio_capture_ut)
