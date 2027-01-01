# Tiberium Beats - sound engine.
# SPDX-License-Identifier: GPL-3.0-or-later
cmake_minimum_required(VERSION 3.18)
project(tiberium_engine CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(tb_engine STATIC
    src/drum_voice.cpp
    src/pattern.cpp
    src/master.cpp
    src/engine.cpp
    src/wav_writer.cpp
    src/wavetable.cpp
    src/synth.cpp
    src/recorder.cpp
    src/song.cpp
    src/fx_lanes.cpp
    src/inserts.cpp
    src/sampler.cpp)
target_include_directories(tb_engine PUBLIC include)
if(NOT MSVC)
    target_compile_options(tb_engine PRIVATE -Wall -Wextra -O2)
endif()

# Desktop-only: tests and the demo renderer (not built for Android).
if(NOT ANDROID)
    find_package(Threads REQUIRED)
    add_executable(tb_tests tests/engine_tests.cpp)
    target_link_libraries(tb_tests PRIVATE tb_engine Threads::Threads)
    add_executable(tb_synth_tests tests/synth_tests.cpp)
    target_link_libraries(tb_synth_tests PRIVATE tb_engine)
    add_executable(tb_recorder_tests tests/recorder_tests.cpp)
    target_link_libraries(tb_recorder_tests PRIVATE tb_engine Threads::Threads)
    add_executable(tb_fx_tests tests/fx_tests.cpp)
    target_link_libraries(tb_fx_tests PRIVATE tb_engine)
    add_executable(tb_insert_tests tests/insert_tests.cpp)
    target_link_libraries(tb_insert_tests PRIVATE tb_engine)
    add_executable(tb_render_demo tools/render_demo.cpp)
    target_link_libraries(tb_render_demo PRIVATE tb_engine)
    add_executable(tb_render_synth_demo tools/render_synth_demo.cpp)
    target_link_libraries(tb_render_synth_demo PRIVATE tb_engine)
    enable_testing()
    add_test(NAME engine_tests COMMAND tb_tests)
    add_test(NAME synth_tests COMMAND tb_synth_tests)
    add_test(NAME recorder_tests COMMAND tb_recorder_tests)
    add_test(NAME fx_tests COMMAND tb_fx_tests)
    add_test(NAME insert_tests COMMAND tb_insert_tests)
endif()
