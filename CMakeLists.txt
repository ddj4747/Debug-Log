cmake_minimum_required(VERSION 3.21)
if(POLICY CMP0167)
    cmake_policy(SET CMP0167 NEW)
endif()

project(Debug-Log LANGUAGES CXX)

option(DEBUG_LOG_DISABLE_LOGGING "Disable all logging" OFF)
option(DEBUG_LOG_DISABLE_CONSOLE_LOGGING "Disable console logging" OFF)
option(DEBUG_LOG_DISABLE_FILE_LOGGING "Disable file logging" OFF)
option(DEBUG_LOG_DISABLE_STACKTRACE "Disable stacktrace capture" OFF)
option(DEBUG_LOG_TESTS_ENABLED "Build Debug-Log unit tests" OFF)
option(DEBUG_LOG_BENCHMARKS_ENABLED "Build Debug-Log benchmarks" OFF)

include(FetchContent)

find_package(fmt QUIET)
if(NOT fmt_FOUND)
    FetchContent_Declare(
        fmt
        GIT_REPOSITORY https://github.com/fmtlib/fmt.git
        GIT_TAG        11.2.0
        GIT_SHALLOW    TRUE
    )
    FetchContent_MakeAvailable(fmt)
endif()

if(NOT DEBUG_LOG_DISABLE_STACKTRACE)
    find_package(Boost QUIET)
endif()

add_library(Debug-Log STATIC
    src/DebugLog.cpp
)
add_library(Debug-Log::Debug-Log ALIAS Debug-Log)

target_compile_features(Debug-Log PUBLIC cxx_std_17)
set_target_properties(Debug-Log PROPERTIES CXX_EXTENSIONS OFF)

target_include_directories(Debug-Log
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/inc>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/third_party/utfcpp
)

if(MSVC)
    target_compile_options(Debug-Log
        PUBLIC  /utf-8
        PRIVATE /W4
    )
else()
    target_compile_options(Debug-Log
        PRIVATE -Wall -Wextra -Wpedantic
    )
endif()

target_link_libraries(Debug-Log PUBLIC fmt::fmt)

if(Boost_FOUND AND NOT DEBUG_LOG_DISABLE_STACKTRACE)
    if(APPLE)
        target_compile_definitions(Debug-Log PRIVATE BOOST_STACKTRACE_GNU_SOURCE_NOT_REQUIRED)
    elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        target_compile_definitions(Debug-Log PRIVATE _GNU_SOURCE)
        target_link_libraries(Debug-Log PRIVATE ${CMAKE_DL_LIBS})
    endif()

    target_link_libraries(Debug-Log PRIVATE Boost::boost)
else()
    target_compile_definitions(Debug-Log PRIVATE DEBUG_LOG_DISABLE_STACKTRACE)
endif()

if(ANDROID)
    target_link_libraries(Debug-Log PRIVATE log)
endif()

if(DEBUG_LOG_DISABLE_LOGGING OR (DEBUG_LOG_DISABLE_CONSOLE_LOGGING AND DEBUG_LOG_DISABLE_FILE_LOGGING))
    target_compile_definitions(Debug-Log
        PUBLIC  DEBUG_LOG_DISABLE_LOGGING
        PRIVATE DEBUG_LOG_DISABLE_CONSOLE_LOGGING DEBUG_LOG_DISABLE_FILE_LOGGING
    )
else()
    if(DEBUG_LOG_DISABLE_CONSOLE_LOGGING)
        target_compile_definitions(Debug-Log PRIVATE DEBUG_LOG_DISABLE_CONSOLE_LOGGING)
    endif()

    if(DEBUG_LOG_DISABLE_FILE_LOGGING)
        target_compile_definitions(Debug-Log PRIVATE DEBUG_LOG_DISABLE_FILE_LOGGING)
    endif()
endif()

if(DEBUG_LOG_TESTS_ENABLED)
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
    FetchContent_Declare(
        googletest
        GIT_REPOSITORY https://github.com/google/googletest.git
        GIT_TAG        v1.15.2
        GIT_SHALLOW    TRUE
    )
    FetchContent_MakeAvailable(googletest)

    include(GoogleTest)
    enable_testing()

    add_executable(DebugLogTests
        tests/LogTest.cpp
    )
    target_link_libraries(DebugLogTests PRIVATE Debug-Log::Debug-Log GTest::gtest_main)
    if(MSVC)
        target_compile_options(DebugLogTests PRIVATE /W4)
    else()
        target_compile_options(DebugLogTests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    gtest_discover_tests(DebugLogTests)
endif()

if(DEBUG_LOG_BENCHMARKS_ENABLED)
    set(BENCHMARK_ENABLE_TESTING OFF CACHE BOOL "" FORCE)
    set(BENCHMARK_ENABLE_GTEST_TESTS OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(
        google-benchmark
        GIT_REPOSITORY https://github.com/google/benchmark.git
        GIT_TAG        v1.9.1
        GIT_SHALLOW    TRUE
    )
    FetchContent_MakeAvailable(google-benchmark)

    add_executable(DebugLogBenchmark
        benchmark/log_benchmark.cpp
    )
    target_link_libraries(DebugLogBenchmark PRIVATE Debug-Log::Debug-Log benchmark::benchmark)
    if(MSVC)
        target_compile_options(DebugLogBenchmark PRIVATE /W4)
    else()
        target_compile_options(DebugLogBenchmark PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endif()
