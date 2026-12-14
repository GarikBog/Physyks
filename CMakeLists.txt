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

add_executable(physycs_kursovaya
    src/main.cpp
    src/Game.h
    src/Game.cpp
    src/ClickableObject.h
    src/ClickableObject.cpp
    src/DrawableObject.h
    src/DrawableObject.cpp
)

target_compile_features(physycs_kursovaya PRIVATE cxx_std_20)
set_target_properties(physycs_kursovaya PROPERTIES CXX_EXTENSIONS OFF)
target_link_libraries(physycs_kursovaya PRIVATE sfml-graphics sfml-window sfml-system)

if(WIN32 AND BUILD_SHARED_LIBS)
    add_custom_command(TARGET physycs_kursovaya POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:sfml-graphics>
            $<TARGET_FILE:sfml-window>
            $<TARGET_FILE:sfml-system>
            $<TARGET_FILE_DIR:physycs_kursovaya>
        VERBATIM
    )
endif()

if(MSVC)
    target_compile_options(physycs_kursovaya PRIVATE /W4 /utf-8)
else()
    target_compile_options(physycs_kursovaya PRIVATE -Wall -Wextra -Wpedantic)
endif()

