# Tiberium Beats - native library for Android.
# SPDX-License-Identifier: GPL-3.0-or-later
cmake_minimum_required(VERSION 3.22.1)
project(tiberium CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# The shared sound engine (same code the desktop tests use).
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../../../../../engine ${CMAKE_BINARY_DIR}/engine)

find_package(oboe REQUIRED CONFIG)

add_library(tiberium SHARED
    jni_bridge.cpp
    audio_stream.cpp)
target_link_libraries(tiberium PRIVATE tb_engine oboe::oboe android log)
