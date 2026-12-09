# EXC-08, MOD-10, COM-08, OPS-04 and OPS-05 acceptance targets.
#
# Every module registered here is header-only with no link dependencies.
# Include this file once from the root CMakeLists.txt, anywhere after the
# project() call:
#   include(server/tests/queue_additions_tests.cmake)

function(poko_add_queue_addition_test target source include_dir)
  add_executable(${target} ${source})
  target_include_directories(${target} PRIVATE ${include_dir})
  target_compile_features(${target} PRIVATE cxx_std_20)
  set_target_properties(${target} PROPERTIES CXX_EXTENSIONS OFF)
  add_test(NAME ${target} COMMAND ${target})
  set_tests_properties(${target} PROPERTIES TIMEOUT 30)
endfunction()

# EXC-08: per-trader trade trust score.
poko_add_queue_addition_test(pokox_economy_trade_trust_test
  server/economy/tests/trade_trust_test.cpp
  server/economy/include)
