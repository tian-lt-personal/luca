find_package(GTest CONFIG REQUIRED)

add_executable(luca_tests diag_tests.cpp dump_tests.cpp emit_v_tests.cpp ir_tests.cpp lexer_tests.cpp parser_tests.cpp utils_tests.cpp)
target_link_libraries(luca_tests PRIVATE luca GTest::gtest_main)

include(GoogleTest)
gtest_discover_tests(luca_tests)
