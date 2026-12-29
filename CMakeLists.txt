cmake_minimum_required(VERSION 3.25)
project(guitar-rig VERSION 0.1.0 LANGUAGES C CXX)

# The only place the user-visible name is set. The final name is still to be chosen.
set(RIG_PRODUCT_NAME "Guitar and Mic")

option(RIG_BUILD_APP "Build the JUCE application" ON)
set(RIG_SANITIZE "" CACHE STRING "Value for -fsanitize=, e.g. address,undefined or realtime")
include(CTest)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(CMAKE_CXX_FLAGS MATCHES "-ffast-math|-Ofast")
  message(FATAL_ERROR "-ffast-math removes the NaN/Inf checks that protect the output.")
endif()
if(RIG_SANITIZE)
  add_compile_options(-fsanitize=${RIG_SANITIZE} -fno-sanitize-recover=all -fno-omit-frame-pointer)
  add_link_options(-fsanitize=${RIG_SANITIZE})
endif()

include(cmake/Dependencies.cmake)

# Strict warnings for our code only, never for third-party code.
add_library(rig_warnings INTERFACE)
target_compile_options(rig_warnings INTERFACE
  -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion -Wdouble-promotion -Wnon-virtual-dtor -Werror)

# Dependencies point one way: ui -> app -> engine -> dsp (scripts/check_layers.py enforces it).
add_subdirectory(src)
if(BUILD_TESTING)
  add_subdirectory(tests)
endif()
