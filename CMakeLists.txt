cmake_minimum_required(VERSION 3.22)
set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "")
project(LeoPlugins VERSION 0.1.0 LANGUAGES C CXX OBJC OBJCXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_subdirectory(external/JUCE)
include(cmake/PluginDefaults.cmake)

add_subdirectory(Dynamics/Sidechain/Ressac)
add_subdirectory(Dynamics/Multiband/Laminoir)
add_subdirectory(Mastering/Chain/Vernis)
add_subdirectory(Vocal/Chain/Luette)
