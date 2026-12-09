# G11: concurrent CCU race gate over the BAK-11 slot registry.
# Include this file once from the root CMakeLists.txt inside BUILD_TESTING:
#   include(server/matchmaker/tests/matchmaker_gate_tests.cmake)

add_executable(pokox_matchmaker_ccu_race_test
  server/matchmaker/tests/unit/ccu_race_test.cpp)
target_include_directories(pokox_matchmaker_ccu_race_test
  PRIVATE server/matchmaker/include server/net/include)
target_link_libraries(pokox_matchmaker_ccu_race_test PRIVATE Threads::Threads)
target_compile_features(pokox_matchmaker_ccu_race_test PRIVATE cxx_std_20)
set_target_properties(pokox_matchmaker_ccu_race_test PROPERTIES CXX_EXTENSIONS OFF)
add_test(NAME pokox_matchmaker_ccu_race_test COMMAND pokox_matchmaker_ccu_race_test)
set_tests_properties(pokox_matchmaker_ccu_race_test PROPERTIES TIMEOUT 120)
