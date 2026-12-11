cmake_minimum_required(VERSION 3.21)

project(TuffChop VERSION 0.6.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(TUFF_TARGET "desktop" CACHE STRING "Build target: vita or desktop")
set_property(CACHE TUFF_TARGET PROPERTY STRINGS vita desktop)

add_subdirectory(third_party)
add_subdirectory(core)
add_subdirectory(ui)

if(TUFF_TARGET STREQUAL "vita")
  add_subdirectory(platform/vita)
elseif(TUFF_TARGET STREQUAL "desktop")
  add_subdirectory(platform/desktop)
else()
  message(FATAL_ERROR "Unknown TUFF_TARGET '${TUFF_TARGET}' (expected vita or desktop)")
endif()
