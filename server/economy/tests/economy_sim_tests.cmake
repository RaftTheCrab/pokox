# SIM-01..08: dependency-free economy simulator acceptance targets.
# Include this file once, immediately after poko_economy_rate is defined:
#   include(server/economy/tests/economy_sim_tests.cmake)

function(poko_add_economy_sim_test target source)
  add_executable(${target} ${source} ${ARGN})
  target_link_libraries(${target} PRIVATE poko_economy_rate)
  target_compile_features(${target} PRIVATE cxx_std_20)
  set_target_properties(${target} PROPERTIES CXX_EXTENSIONS OFF)
  add_test(NAME ${target} COMMAND ${target})
  set_tests_properties(${target} PROPERTIES TIMEOUT 30)
endfunction()

poko_add_economy_sim_test(
  pokox_economy_sim_test
  server/economy/tests/sim_test.cpp)

poko_add_economy_sim_test(
  pokox_economy_sim_shock_test
  server/economy/tests/sim_shock_test.cpp)

poko_add_economy_sim_test(
  pokox_economy_sim_golden_test
  server/economy/tests/sim_golden_test.cpp)

poko_add_economy_sim_test(
  pokox_economy_sim_tuning_test
  server/economy/tests/sim_tuning_test.cpp
  studio/windows/simulator/tuning/tuning_panel.cpp)
