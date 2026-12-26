# Checks the Home Assistant side of the panel on a computer. It needs neither
# Deki nor a board:
#   cmake -S tests -B tests/build && cmake --build tests/build && ctest --test-dir tests/build
cmake_minimum_required(VERSION 3.20)
project(HomePanelTests CXX)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
file(GLOB PANEL_SOURCES ../src/net/*.cpp ../src/ha/*.cpp ../src/art/ArtSettings.cpp ../src/art/Blend.cpp ../src/art/ColourPaint.cpp ../src/art/Photo.cpp ../src/art/Painter.cpp ../src/art/OpeningArt.cpp ../src/common/HomeClock.cpp ../src/common/TextEdit.cpp ../src/common/Theme.cpp ../src/common/Glaze.cpp ../src/cards/TileFill.cpp ../src/cards/TileGrid.cpp ../src/live/LiveThings.cpp ../src/live/ScaledPart.cpp ../src/screen/ScreenSettings.cpp)
# The one that keeps the setup is made with Deki's file system
list(FILTER PANEL_SOURCES EXCLUDE REGEX "HomeStore")
add_executable(home_panel_tests Tests.cpp ${PANEL_SOURCES})
target_include_directories(home_panel_tests PRIVATE ../src)
target_compile_options(home_panel_tests PRIVATE -Wall -Wextra)
if(WIN32)
    target_link_options(home_panel_tests PRIVATE -static)
else()
    find_package(Threads REQUIRED)
    target_link_libraries(home_panel_tests PRIVATE Threads::Threads)
endif()
enable_testing()
add_test(NAME home_panel_tests COMMAND home_panel_tests)
