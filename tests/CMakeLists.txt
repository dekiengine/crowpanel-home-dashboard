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

# Whose a finger is, with Deki's own scroll, slider and dial. Only with a Deki
# editor built from source, as it takes what Deki's own tests are made of:
#   -DDEKI_SOURCE=<its folder> -DDEKI_BUILD=<its build folder>
if(DEKI_SOURCE AND DEKI_BUILD)
    set(DEKI_PACKAGES ${DEKI_SOURCE}/../packages)
    file(GLOB_RECURSE DEKI_OBJECTS ${DEKI_BUILD}/tests/CMakeFiles/Deki2DTests.dir/*.obj
         ${DEKI_BUILD}/tests/CMakeFiles/Deki2DTests.dir/*.o)
    list(FILTER DEKI_OBJECTS EXCLUDE REGEX "/tests/[A-Za-z]+Tests\\.cpp")
    add_executable(touch_tests TouchTests.cpp ${DEKI_OBJECTS})
    target_compile_definitions(touch_tests PRIVATE DEKI_2D_EXPORTS DEKI_INPUT_EXPORTS DEKI_RENDERING_EXPORTS
        DEKI_EDITOR DEKI_LOG_ENABLED DEKI_PACKAGE_2D DEKI_PACKAGE_INPUT DEKI_PACKAGE_RENDERING DEKI_TRANSFORM_2D
        DEKI_TRANSFORM_3D DEKI_ENABLE_TRANSPARENCY=true "DEKI_FAST_ATTR=" DEKI_PACKAGE_VERSION="tests")
    target_include_directories(touch_tests PRIVATE ../src ${DEKI_PACKAGES} ${DEKI_PACKAGES}/deki-2d
        ${DEKI_PACKAGES}/deki-rendering ${DEKI_PACKAGES}/deki-input ${DEKI_BUILD}/pkgtests/deki-2d
        ${DEKI_SOURCE}/deki-engine/src ${DEKI_SOURCE}/deki-engine/include ${DEKI_SOURCE}/deki-engine/third_party
        ${DEKI_SOURCE}/deki-editor/include ${DEKI_SOURCE}/deki-profiling-hooks/include
        ${DEKI_BUILD}/deki-engine-build/generated/include
        ${DEKI_BUILD}/_deps/googletest-src/googletest/include)
    target_link_directories(touch_tests PRIVATE ${DEKI_BUILD}/lib)
    target_link_libraries(touch_tests PRIVATE gtest_main freetyped gtest deki-engine-core.dll deki-profiling-hooks.dll)
    add_test(NAME touch_tests COMMAND touch_tests)
    set_tests_properties(touch_tests PROPERTIES ENVIRONMENT_MODIFICATION
        "PATH=path_list_prepend:${DEKI_BUILD}/bin")
endif()
