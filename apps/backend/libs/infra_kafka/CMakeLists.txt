cmake_minimum_required(VERSION 3.24)
project(SeatWiseInfraKafka VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(nlohmann_json CONFIG REQUIRED)
find_package(RdKafka CONFIG QUIET)
if(NOT RdKafka_FOUND)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(RDKAFKA REQUIRED IMPORTED_TARGET rdkafka++)
endif()

add_library(seatwise_infra_kafka STATIC
    src/KafkaClient.cpp
)
target_include_directories(seatwise_infra_kafka
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)
target_link_libraries(seatwise_infra_kafka
    PUBLIC
        seatwise_messaging
        nlohmann_json::nlohmann_json
)
if(RdKafka_FOUND)
    target_link_libraries(seatwise_infra_kafka PUBLIC RdKafka::rdkafka++)
else()
    target_link_libraries(seatwise_infra_kafka PUBLIC PkgConfig::RDKAFKA)
endif()

target_compile_options(seatwise_infra_kafka PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/W4 /permissive- /WX>
    $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror>
)
