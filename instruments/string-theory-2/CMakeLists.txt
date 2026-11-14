cmake_minimum_required(VERSION 3.25)

project(StringTheory2 VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set_property(GLOBAL PROPERTY USE_FOLDERS ON)

option(LOGAN_BUILD_PLUGIN "Build the JUCE plugin (VST3 + Standalone)" ON)
option(LOGAN_BUILD_TESTS "Build the DSP unit tests" ON)
option(LOGAN_BUILD_TOOLS "Build the offline renderer" ON)
option(LOGAN_WEB_UI "Plugin GUI in a web view (ui/); off = generic test editor" ON)

include(cmake/Dependencies.cmake)

# Framework-free DSP core (header-only), shared by plugin, renderer and tests.
add_library(logan_dsp INTERFACE)
target_include_directories(logan_dsp INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_features(logan_dsp INTERFACE cxx_std_20)

if(LOGAN_BUILD_PLUGIN)
    add_subdirectory(src/plugin)
endif()

if(LOGAN_BUILD_TOOLS)
    add_subdirectory(tools/render)
endif()

if(LOGAN_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
