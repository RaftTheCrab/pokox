# EXC-08, MOD-10, COM-08, OPS-04, OPS-05, STU-11, OPS-06, PUB-11, MOD-11,
# OPS-07 and OPS-08 acceptance targets.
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

# P6 D3 (P5 gap 3): the fraud and wash-trade invariants in one dedicated
# binary — no longer riding the step-up harness. fraud.hpp's CaseBook and
# make_reversal have compiled definitions, so this links the same libs the
# step-up harness does instead of the header-only queue-addition helper.
add_executable(pokox_economy_fraud_test server/economy/tests/fraud_test.cpp)
target_include_directories(pokox_economy_fraud_test PRIVATE server/economy/include server/mod/include)
target_compile_features(pokox_economy_fraud_test PRIVATE cxx_std_20)
set_target_properties(pokox_economy_fraud_test PROPERTIES CXX_EXTENSIONS OFF)
target_link_libraries(pokox_economy_fraud_test PRIVATE poko_mod_hash_key poko_mod_audit poko_economy_reversal)
add_test(NAME pokox_economy_fraud_test COMMAND pokox_economy_fraud_test)
set_tests_properties(pokox_economy_fraud_test PROPERTIES TIMEOUT 30)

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

# STU-11: developer revenue dashboard projection (85/15 split, per week).
poko_add_queue_addition_test(pokox_studio_revenue_dashboard_test
  studio/shared/revenue/tests/revenue_dashboard_test.cpp
  studio/shared/revenue/include)

# OPS-06: player support ticket desk.
poko_add_queue_addition_test(pokox_ops_support_tickets_test
  server/ops/tests/unit/support_tickets_test.cpp
  server/ops/include)

# PUB-11: scoped, expiring, revocable developer API keys.
poko_add_queue_addition_test(pokox_publishing_developer_api_keys_test
  server/publishing/tests/unit/developer_api_keys_test.cpp
  server/publishing/include)

# MOD-11: replay clip sharing over recorded sessions.
poko_add_queue_addition_test(pokox_mod_replay_clips_test
  server/mod/tests/unit/replay_clips_test.cpp
  server/mod/include)

# OPS-07: Poko Bot command router and announcement outbox.
poko_add_queue_addition_test(pokox_ops_poko_bot_test
  server/ops/tests/unit/poko_bot_test.cpp
  server/ops/include)

# OPS-08: HF capacity page, a read-only projection over the BAK-11 slot
# registry and BAK-12 wake log (both header-only under server/matchmaker).
poko_add_queue_addition_test(pokox_ops_capacity_page_test
  server/ops/tests/unit/capacity_page_test.cpp
  server/ops/include)
target_include_directories(pokox_ops_capacity_page_test PRIVATE
  server/matchmaker/include)

# LOC-10: platform-neutral Android AccessibilityNodeInfo mapping contract.
# The root includes this fragment after poko_studio_ui_document is defined.
include(studio/shared/ui_document/tests/loc10_tests.cmake)
