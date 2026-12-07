cmake_minimum_required(VERSION 3.24)
project(SeatWiseInfraPg VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(seatwise_infra_pg STATIC
    src/PgRepositories.cpp
    src/PgReservationEngine.cpp
)
target_include_directories(seatwise_infra_pg
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)
target_link_libraries(seatwise_infra_pg
    PUBLIC
        seatwise_domain
        seatwise_auth
        Drogon::Drogon
)
target_compile_options(seatwise_infra_pg PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/W4 /permissive- /WX>
    $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror>
)
