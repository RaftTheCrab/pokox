# CLI-03..07 client core acceptance targets. All modules are header-only.
# Include once from the root CMakeLists.txt, anywhere after project():
#   include(client/windows/core/client_core_tests.cmake)

function(poko_add_client_core_test target source include_dir)
  add_executable(${target} ${source})
  target_include_directories(${target} PRIVATE ${include_dir} server/net/include)
  target_compile_features(${target} PRIVATE cxx_std_20)
  set_target_properties(${target} PROPERTIES CXX_EXTENSIONS OFF)
  add_test(NAME ${target} COMMAND ${target})
  set_tests_properties(${target} PROPERTIES TIMEOUT 60)
endfunction()

# CLI-03: catalog sync and manifest cache.
poko_add_client_core_test(pokox_client_catalog_cache_test
  client/windows/core/catalog/tests/catalog_cache_test.cpp
  client/windows/core/catalog/include)

# CLI-04: patcher with CID verify and resume (1,000 interruptions).
poko_add_client_core_test(pokox_client_patcher_test
  client/windows/core/patcher/tests/patcher_test.cpp
  client/windows/core/patcher/include)

# CLI-05: 8 GiB LRU chunk cache with pinned active chunks.
poko_add_client_core_test(pokox_client_chunk_cache_test
  client/windows/core/cache/tests/chunk_cache_test.cpp
  client/windows/core/cache/include)

# CLI-06: session launch and entitlement gate.
poko_add_client_core_test(pokox_client_launch_gate_test
  client/windows/core/entitlement/tests/launch_gate_test.cpp
  client/windows/core/entitlement/include)

# CLI-07: offline mode and pending sync.
poko_add_client_core_test(pokox_client_offline_mode_test
  client/windows/core/offline/tests/offline_mode_test.cpp
  client/windows/core/offline/include)
