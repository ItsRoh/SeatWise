cmake_minimum_required(VERSION 3.24)
project(SeatWise VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(SEATWISE_BUILD_TESTS "Build GoogleTest unit and integration tests" ON)
option(SEATWISE_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" ON)

function(seatwise_apply_warnings target_name)
    if(MSVC)
        target_compile_options(${target_name} PRIVATE /W4 /permissive-)
        if(SEATWISE_WARNINGS_AS_ERRORS)
            target_compile_options(${target_name} PRIVATE /WX)
        endif()
    else()
        target_compile_options(${target_name} PRIVATE
            -Wall -Wextra -Wpedantic -Wconversion -Wshadow
        )
        if(SEATWISE_WARNINGS_AS_ERRORS)
            target_compile_options(${target_name} PRIVATE -Werror)
        endif()
    endif()
endfunction()

find_package(Drogon CONFIG REQUIRED)
find_package(PostgreSQL REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(hiredis CONFIG QUIET)
if(NOT hiredis_FOUND)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(HIREDIS REQUIRED IMPORTED_TARGET hiredis)
endif()
find_package(RdKafka CONFIG QUIET)
if(NOT RdKafka_FOUND)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(RDKAFKA REQUIRED IMPORTED_TARGET rdkafka++)
endif()

add_subdirectory(libs/domain)
add_subdirectory(libs/auth)
add_subdirectory(libs/infra_pg)
add_subdirectory(libs/infra_redis)

# Common domain/infrastructure library
add_library(seatwise_common STATIC
    libs/common/src/Config.cpp
    libs/common/src/HealthChecker.cpp
)
target_include_directories(seatwise_common
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/libs/common/include
)
target_link_libraries(seatwise_common
    PUBLIC
        Drogon::Drogon
        PostgreSQL::PostgreSQL
        nlohmann_json::nlohmann_json
)
if(hiredis_FOUND)
    target_link_libraries(seatwise_common PUBLIC hiredis::hiredis)
else()
    target_link_libraries(seatwise_common PUBLIC PkgConfig::HIREDIS)
endif()
if(RdKafka_FOUND)
    target_link_libraries(seatwise_common PUBLIC RdKafka::rdkafka++)
else()
    target_link_libraries(seatwise_common PUBLIC PkgConfig::RDKAFKA)
endif()
seatwise_apply_warnings(seatwise_common)

# Modular Monolith executable
add_executable(seatwise_monolith
    src/main.cpp
    src/middleware/AuthMiddleware.cpp
    src/controllers/HealthController.cpp
    src/controllers/AuthController.cpp
    src/controllers/EventsController.cpp
    src/controllers/BookingsController.cpp
)
target_include_directories(seatwise_monolith
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_link_libraries(seatwise_monolith
    PRIVATE
        seatwise_common
        seatwise_domain
        seatwise_auth
        seatwise_infra_pg
)
seatwise_apply_warnings(seatwise_monolith)

if(SEATWISE_BUILD_TESTS)
    enable_testing()
    find_package(GTest CONFIG REQUIRED)
    add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../../tests/unit unit_tests)
endif()
