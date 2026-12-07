cmake_minimum_required(VERSION 3.24)
project(SeatWiseNotificationService VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(nlohmann_json CONFIG REQUIRED)
find_package(RdKafka CONFIG QUIET)
if(NOT RdKafka_FOUND)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(RDKAFKA REQUIRED IMPORTED_TARGET rdkafka++)
endif()

add_subdirectory(../../apps/backend/libs/domain domain_build)
add_subdirectory(../../apps/backend/libs/messaging messaging_build)
add_subdirectory(../../apps/backend/libs/infra_kafka kafka_build)

add_executable(seatwise_notification_service
    src/main.cpp
)
target_link_libraries(seatwise_notification_service
    PRIVATE
        seatwise_infra_kafka
)
target_compile_options(seatwise_notification_service PRIVATE
    -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror
)
