cmake_minimum_required(VERSION 3.24)
project(SeatWiseAuth VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(SEATWISE_AUTH_BUILD_TESTS "Build standalone GoogleTest suite for auth library" OFF)

if(NOT TARGET seatwise_domain)
    add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../domain domain_build)
endif()

add_library(seatwise_auth STATIC
    src/Crypto.cpp
    src/JwtService.cpp
    src/AuthService.cpp
)
target_include_directories(seatwise_auth
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)
target_link_libraries(seatwise_auth
    PUBLIC
        seatwise_domain
)
target_compile_options(seatwise_auth PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/W4 /permissive- /WX>
    $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror>
)

if(SEATWISE_AUTH_BUILD_TESTS)
    enable_testing()
    include(FetchContent)
    FetchContent_Declare(
        googletest
        URL https://github.com/google/googletest/archive/refs/tags/v1.15.2.zip
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    )
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(googletest)

    add_executable(seatwise_auth_tests
        ${CMAKE_CURRENT_SOURCE_DIR}/../../../../tests/unit/auth_test.cpp
    )
    target_link_libraries(seatwise_auth_tests
        PRIVATE
            seatwise_auth
            GTest::gtest_main
    )
    target_compile_options(seatwise_auth_tests PRIVATE
        $<$<CXX_COMPILER_ID:MSVC>:/W4 /permissive- /WX>
        $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror>
    )
    include(GoogleTest)
    gtest_discover_tests(seatwise_auth_tests)
endif()
