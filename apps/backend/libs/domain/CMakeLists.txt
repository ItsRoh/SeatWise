cmake_minimum_required(VERSION 3.24)
project(SeatWiseDomain VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(SEATWISE_DOMAIN_BUILD_TESTS "Build GoogleTest unit tests for domain layer" ON)
option(SEATWISE_DOMAIN_BUILD_DEMO "Build sample domain workflow executable" ON)

add_library(seatwise_domain STATIC
    src/BookingState.cpp
    src/BookingSaga.cpp
    src/Services.cpp
)
target_include_directories(seatwise_domain
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)
target_compile_options(seatwise_domain PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/W4 /permissive- /WX>
    $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror>
)

if(SEATWISE_DOMAIN_BUILD_DEMO)
    add_executable(seatwise_domain_demo
        examples/domain_demo.cpp
    )
    target_link_libraries(seatwise_domain_demo PRIVATE seatwise_domain)
    target_compile_options(seatwise_domain_demo PRIVATE
        $<$<CXX_COMPILER_ID:MSVC>:/W4 /permissive- /WX>
        $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror>
    )
endif()

if(SEATWISE_DOMAIN_BUILD_TESTS)
    enable_testing()
    include(FetchContent)
    FetchContent_Declare(
        googletest
        URL https://github.com/google/googletest/archive/refs/tags/v1.15.2.zip
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    )
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(googletest)

    add_executable(seatwise_domain_tests
        ${CMAKE_CURRENT_SOURCE_DIR}/../../../../tests/unit/domain_test.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/../../../../tests/unit/concurrency_test.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/../../../../tests/unit/payment_saga_test.cpp
    )
    target_link_libraries(seatwise_domain_tests
        PRIVATE
            seatwise_domain
            GTest::gtest_main
    )
    target_compile_options(seatwise_domain_tests PRIVATE
        $<$<CXX_COMPILER_ID:MSVC>:/W4 /permissive- /WX>
        $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror>
    )

    include(GoogleTest)
    gtest_discover_tests(seatwise_domain_tests)
endif()
