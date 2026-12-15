add_executable(ashwa_tests tests.cpp)
target_link_libraries(ashwa_tests PRIVATE ashwa_lib)
add_test(NAME ashwa_tests COMMAND ashwa_tests)
set_tests_properties(ashwa_tests PROPERTIES TIMEOUT 600)
