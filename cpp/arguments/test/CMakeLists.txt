add_executable(
  test_arguments
  test_arguments.cpp
)

target_link_libraries(
  test_arguments
  basis::arguments
  GTest::gtest_main
)

include(GoogleTest REQUIRED)
gtest_discover_tests(test_arguments)
