cmake_minimum_required(VERSION 3.20)

project(PhysycsKursovaya VERSION 0.1.0 LANGUAGES CXX)

# Refresh extracted timestamps when using CMake 3.24 or newer.
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()

include(FetchContent)

# Static SFML avoids copying SFML DLLs beside the executable.
option(BUILD_SHARED_LIBS "Build shared libraries" OFF)
set(SFML_BUILD_AUDIO OFF CACHE BOOL "Build SFML audio module" FORCE)
set(SFML_BUILD_NETWORK OFF CACHE BOOL "Build SFML network module" FORCE)
set(SFML_BUILD_EXAMPLES OFF CACHE BOOL "Build SFML examples" FORCE)
set(SFML_BUILD_DOC OFF CACHE BOOL "Build SFML documentation" FORCE)
set(SFML_BUILD_TEST_SUITE OFF CACHE BOOL "Build SFML tests" FORCE)

FetchContent_Declare(SFML
    URL https://www.sfml-dev.org/files/SFML-2.6.2-sources.zip
    URL_HASH SHA256=19d6dbd9c901c74441d9888c13cb1399f614fe8993d59062a72cfbceb00fed04
)
FetchContent_MakeAvailable(SFML)

set(GAME_SOURCES
    src/Game.h
    src/Game.cpp
    src/FractureSolver.cpp
    src/FractureSolver.h
    src/Config.h
    src/Config.cpp
    src/Triangle.h
    src/Triangle.cpp
    src/PhysObject.h
    src/PhysObject.cpp
    src/ClickableObject.h
    src/ClickableObject.cpp
    src/DrawableObject.h
    src/DrawableObject.cpp
)

add_library(game_core STATIC ${GAME_SOURCES})
target_compile_features(game_core PUBLIC cxx_std_20)
target_include_directories(game_core PUBLIC src)
target_compile_definitions(game_core PRIVATE GAME_CONFIG_PATH="${CMAKE_CURRENT_SOURCE_DIR}/config.ini")
target_link_libraries(game_core PUBLIC sfml-graphics sfml-window sfml-system)

add_executable(physycs_kursovaya src/main.cpp config.ini)
target_link_libraries(physycs_kursovaya PRIVATE game_core)
set_property(DIRECTORY PROPERTY VS_STARTUP_PROJECT physycs_kursovaya)

add_executable(split_demo examples/SplitDemo.cpp)
target_link_libraries(split_demo PRIVATE game_core)

option(PHYS_BUILD_TESTS "Build geometry tests" OFF)
if(PHYS_BUILD_TESTS)
    enable_testing()
    add_executable(geometry_tests tests/GeometryTests.cpp)
    target_link_libraries(geometry_tests PRIVATE game_core)
    add_test(NAME geometry COMMAND geometry_tests)
endif()

set(project_targets game_core physycs_kursovaya split_demo)
if(PHYS_BUILD_TESTS)
    list(APPEND project_targets geometry_tests)
endif()

foreach(target IN LISTS project_targets)
    set_target_properties(${target} PROPERTIES CXX_EXTENSIONS OFF)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /utf-8)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    if(WIN32 AND BUILD_SHARED_LIBS AND NOT target STREQUAL "game_core")
        add_custom_command(TARGET ${target} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                $<TARGET_FILE:sfml-graphics>
                $<TARGET_FILE:sfml-window>
                $<TARGET_FILE:sfml-system>
                $<TARGET_FILE_DIR:${target}>
            VERBATIM
        )
    endif()
endforeach()
