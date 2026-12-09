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

# MOD-10: per-game moderation trust score.
poko_add_queue_addition_test(pokox_mod_game_trust_test
  server/mod/tests/unit/game_trust_test.cpp
  server/mod/include)

# COM-08: cross-game achievement ledger.
poko_add_queue_addition_test(pokox_identity_cross_game_achievements_test
  server/identity/tests/unit/cross_game_achievements_test.cpp
  server/identity/include)

# OPS-04: seasonal event calendar.
poko_add_queue_addition_test(pokox_ops_seasonal_events_test
  server/ops/tests/unit/seasonal_events_test.cpp
  server/ops/include)

# OPS-05: news and blog publishing state machine.
poko_add_queue_addition_test(pokox_ops_news_test
  server/ops/tests/unit/news_test.cpp
  server/ops/include)
