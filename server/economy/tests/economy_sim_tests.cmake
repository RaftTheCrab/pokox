# SIM-01..08, G10 and ECO-07: dependency-free economy acceptance targets.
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

poko_add_economy_sim_test(
  pokox_economy_ledger_conservation_test
  server/economy/tests/ledger_conservation_test.cpp)
set_tests_properties(pokox_economy_ledger_conservation_test
  PROPERTIES TIMEOUT 180)

# ECO-07: every R input published and recomputable.
poko_add_economy_sim_test(
  pokox_economy_rate_publication_test
  server/economy/tests/rate_publication_test.cpp)
