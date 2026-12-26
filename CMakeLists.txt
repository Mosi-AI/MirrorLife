cmake_minimum_required(VERSION 3.16)
project(MirrorLife VERSION 0.1.0 LANGUAGES CXX)

# The same public headers can also be consumed from a parent CMake project.
add_library(mirrorlife_rally INTERFACE)
add_library(MirrorLife::Rally ALIAS mirrorlife_rally)
target_compile_features(mirrorlife_rally INTERFACE cxx_std_17)
target_include_directories(mirrorlife_rally INTERFACE
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/physics>"
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/gameplay>")

add_library(mirrorlife_residents INTERFACE)
add_library(MirrorLife::Residents ALIAS mirrorlife_residents)
target_compile_features(mirrorlife_residents INTERFACE cxx_std_17)
target_include_directories(mirrorlife_residents INTERFACE
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src/residents>")

if(NOT CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    return()
endif()

function(mirrorlife_program name file library)
    add_executable(${name} ${file})
    target_link_libraries(${name} PRIVATE ${library})
    set_target_properties(${name} PROPERTIES CXX_EXTENSIONS OFF)
    if(MSVC)
        target_compile_options(${name} PRIVATE /utf-8 /W4 /permissive-)
        set_property(TARGET ${name} PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    else()
        target_compile_options(${name} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endfunction()

mirrorlife_program(simulate_ball examples/simulate_ball/main.cpp MirrorLife::Rally)
mirrorlife_program(rally_events examples/simulate_ball/rally_events.cpp MirrorLife::Rally)
mirrorlife_program(replay_rally examples/replay_rally/main.cpp MirrorLife::Rally)
mirrorlife_program(clean_run examples/residents/clean_run.cpp MirrorLife::Residents)

set(fixture_dir "${CMAKE_CURRENT_SOURCE_DIR}/examples/replay_rally/data")
foreach(file IN ITEMS shots.csv samples.csv)
    configure_file("${fixture_dir}/${file}" "rally-data/${file}" COPYONLY)
endforeach()

include(CTest)
if(BUILD_TESTING)
    mirrorlife_program(rally_tests tests/physics/rally_tests.cpp MirrorLife::Rally)
    target_include_directories(rally_tests PRIVATE examples/simulate_ball examples/replay_rally)
    add_test(NAME rally_physics COMMAND rally_tests "${fixture_dir}")
    add_test(NAME rally_replay COMMAND replay_rally)
    add_test(NAME rally_angle COMMAND simulate_ball --stroke chop --angle 2)
    add_test(NAME rally_match COMMAND rally_events)
    add_test(NAME clean_run_self_test COMMAND clean_run --self-test)

    # The standalone SDK omits the Unreal project. The full checkout needs
    # only this portable header, no engine installation or downloaded assets.
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/Unreal/Source/Qilan/QilanGouacheField.h")
        add_executable(gouache_tests tests/physics/gouache_tests.cpp)
        target_compile_features(gouache_tests PRIVATE cxx_std_17)
        target_include_directories(gouache_tests PRIVATE Unreal/Source/Qilan)
        set_target_properties(gouache_tests PROPERTIES CXX_EXTENSIONS OFF)
        add_test(NAME gouache_paper COMMAND gouache_tests)
    endif()
endif()
