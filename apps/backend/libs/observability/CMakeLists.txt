cmake_minimum_required(VERSION 3.24)
project(SeatWiseObservability VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(SEATWISE_OBS_BUILD_TESTS "Build GoogleTest suite for observability" OFF)

if(NOT TARGET seatwise_domain)
    add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../domain domain_build)
endif()

add_library(seatwise_observability INTERFACE)
target_include_directories(seatwise_observability
    INTERFACE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)
target_link_libraries(seatwise_observability
    INTERFACE
        seatwise_domain
)

if(SEATWISE_OBS_BUILD_TESTS)
    enable_testing()
    include(FetchContent)
    FetchContent_Declare(
        googletest
        URL https://github.com/google/googletest/archive/refs/tags/v1.15.2.zip
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    )
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(googletest)

    add_executable(seatwise_observability_tests
        ${CMAKE_CURRENT_SOURCE_DIR}/../../../../tests/unit/observability_security_test.cpp
    )
    target_link_libraries(seatwise_observability_tests
        PRIVATE
            seatwise_observability
            GTest::gtest_main
    )
    target_compile_options(seatwise_observability_tests PRIVATE
        -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror
    )
    include(GoogleTest)
    gtest_discover_tests(seatwise_observability_tests)
endif()
