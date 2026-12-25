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

# Unified client core library (auth + catalog + chunk cache + launch coordinator).
add_library(poko_client_core STATIC
  client/windows/core/auth/src/auth_session.cpp
  client/windows/core/session/src/client_app.cpp)
target_include_directories(poko_client_core PUBLIC
  client/windows/core/auth/include
  client/windows/core/session/include
  client/windows/core/catalog/include
  client/windows/core/cache/include
  client/windows/core/entitlement/include
  client/windows/core/offline/include
  server/net/include)
target_compile_features(poko_client_core PUBLIC cxx_std_20)
set_target_properties(poko_client_core PROPERTIES CXX_EXTENSIONS OFF)

add_executable(pokox_client_app_test
  client/windows/core/session/tests/client_app_test.cpp)
target_link_libraries(pokox_client_app_test PRIVATE poko_client_core)
target_compile_features(pokox_client_app_test PRIVATE cxx_std_20)
set_target_properties(pokox_client_app_test PROPERTIES CXX_EXTENSIONS OFF)
add_test(NAME pokox_client_app_test COMMAND pokox_client_app_test)
set_tests_properties(pokox_client_app_test PROPERTIES TIMEOUT 15)
