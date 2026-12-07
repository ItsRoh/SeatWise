cmake_minimum_required(VERSION 3.24)
project(SeatWisePaymentService VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Drogon CONFIG REQUIRED)
find_package(PostgreSQL REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)

add_subdirectory(../../apps/backend/libs/domain domain_build)
add_subdirectory(../../apps/backend/libs/auth auth_build)
add_subdirectory(../../apps/backend/libs/infra_pg infra_pg_build)

add_executable(seatwise_payment_service
    src/main.cpp
    ../../apps/backend/src/middleware/AuthMiddleware.cpp
    ../../apps/backend/src/controllers/BookingsController.cpp
)
target_include_directories(seatwise_payment_service PRIVATE ../../apps/backend/src)
target_link_libraries(seatwise_payment_service PRIVATE seatwise_infra_pg Drogon::Drogon nlohmann_json::nlohmann_json)
target_compile_options(seatwise_payment_service PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror)
