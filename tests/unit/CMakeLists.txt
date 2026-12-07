add_executable(seatwise_unit_tests
    common_test.cpp
)

target_link_libraries(seatwise_unit_tests
    PRIVATE
        seatwise_common
        GTest::gtest_main
)

seatwise_apply_warnings(seatwise_unit_tests)

include(GoogleTest)
gtest_discover_tests(seatwise_unit_tests)
