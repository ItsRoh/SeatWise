cmake_minimum_required(VERSION 3.24)
project(SeatWiseMessaging VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(SEATWISE_MESSAGING_BUILD_TESTS "Build standalone GoogleTest suite for messaging" OFF)

if(NOT TARGET seatwise_domain)
    add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../domain domain_build)
endif()

add_library(seatwise_messaging STATIC
    src/OutboxAndConsumer.cpp
    src/Workers.cpp
)
target_include_directories(seatwise_messaging
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_CURRENT_SOURCE_DIR}/../observability/include
)
target_link_libraries(seatwise_messaging
    PUBLIC
        seatwise_domain
)
target_compile_options(seatwise_messaging PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/W4 /permissive- /WX>
    $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror>
)

if(SEATWISE_MESSAGING_BUILD_TESTS)
    enable_testing()
    include(FetchContent)
    FetchContent_Declare(
        googletest
        URL https://github.com/google/googletest/archive/refs/tags/v1.15.2.zip
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    )
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(googletest)

    add_executable(seatwise_messaging_tests
        ${CMAKE_CURRENT_SOURCE_DIR}/../../../../tests/unit/kafka_outbox_test.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/../../../../tests/unit/failure_injection_test.cpp
    )
    target_link_libraries(seatwise_messaging_tests
        PRIVATE
            seatwise_messaging
            GTest::gtest_main
    )
    target_compile_options(seatwise_messaging_tests PRIVATE
        $<$<CXX_COMPILER_ID:MSVC>:/W4 /permissive- /WX>
        $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror>
    )
    include(GoogleTest)
    gtest_discover_tests(seatwise_messaging_tests)
endif()
