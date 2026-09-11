add_library(eq_core)

target_sources(eq_core
    PRIVATE
        src/EqModel.cpp
        src/Subscription.cpp
        src/CallbackList.cpp
        include/eq_core/Subscription.hpp
        include/eq_core/CallbackList.hpp
        include/eq_core/BandParameters.hpp
        include/eq_core/FreqEnvelope.hpp
        include/eq_core/FrequencyTable.hpp
        include/eq_core/IEqModel.hpp
        include/eq_core/IMatchingStatus.hpp
        include/eq_core/IMatchingController.hpp
        include/eq_core/IRealtimeSpectrum.hpp
        include/eq_core/EqModel.hpp
)

target_include_directories(eq_core
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

# --- Tests ---
add_executable(eq_core_ut
    test/EqModelTest.cpp
)

target_link_libraries(eq_core_ut
    PRIVATE
        eq_core
        GTest::gtest_main
)

include(GoogleTest)
gtest_discover_tests(eq_core_ut)
add_dependencies(ut eq_core_ut)
