add_library(gui)

target_sources(gui
    PRIVATE
        src/MatchGEQEditor.cpp
        src/theme/Colors.hpp
        src/theme/MatchGEQLookAndFeel.hpp
        src/theme/MatchGEQLookAndFeel.cpp
        src/widgets/BandSlider.hpp
        src/widgets/BandSlider.cpp
        src/widgets/EqCurveDisplay.hpp
        src/widgets/EqCurveDisplay.cpp
        src/widgets/FrequencyLabels.hpp
        src/widgets/FrequencyLabels.cpp
        src/widgets/DbValueStrip.hpp
        src/widgets/DbValueStrip.cpp
        src/panels/EqPanel.hpp
        src/panels/EqPanel.cpp
        src/panels/ControlBar.hpp
        src/panels/ControlBar.cpp
        src/panels/MatchDrawer.hpp
        src/panels/MatchDrawer.cpp
include/gui/MatchGEQEditor.hpp
)

target_include_directories(gui
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(gui
    PUBLIC
        eq_core
        juce::juce_gui_basics
)
