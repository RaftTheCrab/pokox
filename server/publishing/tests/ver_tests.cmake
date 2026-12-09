# VER-01..16 acceptance tests. Include from the root CMakeLists.txt after the
# poko_publishing_release_registry block.

add_library(poko_publishing_ver STATIC
  server/publishing/src/glyph_table.cpp
  server/publishing/src/word_validator.cpp
  server/publishing/src/word_key.cpp)
target_include_directories(poko_publishing_ver PUBLIC
  server/publishing/include
  server/net/include)
target_compile_features(poko_publishing_ver PUBLIC cxx_std_20)

function(poko_add_ver_test name source)
  add_executable(${name} ${source})
  target_link_libraries(${name} PRIVATE poko_publishing_ver)
  set_target_properties(${name} PROPERTIES CXX_EXTENSIONS OFF)
  add_test(NAME ${name} COMMAND ${name})
  set_tests_properties(${name} PROPERTIES TIMEOUT 30)
endfunction()

poko_add_ver_test(pokox_publishing_glyph_table_test
  server/publishing/tests/unit/glyph_table_test.cpp)
poko_add_ver_test(pokox_publishing_word_validator_test
  server/publishing/tests/unit/word_validator_test.cpp)
poko_add_ver_test(pokox_publishing_word_key_test
  server/publishing/tests/unit/word_key_test.cpp)
poko_add_ver_test(pokox_publishing_github_release_test
  server/publishing/tests/unit/github_release_test.cpp)
poko_add_ver_test(pokox_publishing_client_latest_test
  server/publishing/tests/unit/client_latest_test.cpp)
poko_add_ver_test(pokox_publishing_installer_verify_test
  server/publishing/tests/unit/installer_verify_test.cpp)
poko_add_ver_test(pokox_publishing_installer_mirror_test
  server/publishing/tests/unit/installer_mirror_test.cpp)
poko_add_ver_test(pokox_publishing_delta_patch_test
  server/publishing/tests/unit/delta_patch_test.cpp)
poko_add_ver_test(pokox_publishing_apk_sideload_test
  server/publishing/tests/unit/apk_sideload_test.cpp)

if(TARGET poko_publishing_release_registry)
  add_executable(pokox_publishing_registry_position_test
    server/publishing/tests/unit/registry_position_test.cpp)
  target_link_libraries(pokox_publishing_registry_position_test PRIVATE
    poko_publishing_release_registry)
  set_target_properties(pokox_publishing_registry_position_test PROPERTIES CXX_EXTENSIONS OFF)
  add_test(NAME pokox_publishing_registry_position_test
    COMMAND pokox_publishing_registry_position_test)
  set_tests_properties(pokox_publishing_registry_position_test PROPERTIES TIMEOUT 30)

  add_library(poko_publishing_gate STATIC server/publishing/src/publish_gate.cpp)
  target_link_libraries(poko_publishing_gate PUBLIC
    poko_publishing_ver poko_publishing_release_registry)
  target_compile_features(poko_publishing_gate PUBLIC cxx_std_20)
  add_executable(pokox_publishing_publish_gate_test
    server/publishing/tests/unit/publish_gate_test.cpp)
  target_link_libraries(pokox_publishing_publish_gate_test PRIVATE poko_publishing_gate)
  set_target_properties(pokox_publishing_publish_gate_test PROPERTIES CXX_EXTENSIONS OFF)
  add_test(NAME pokox_publishing_publish_gate_test COMMAND pokox_publishing_publish_gate_test)
  set_tests_properties(pokox_publishing_publish_gate_test PROPERTIES TIMEOUT 30)

  add_executable(pokox_publishing_atomic_publish_test
    server/publishing/tests/unit/atomic_publish_test.cpp)
  target_link_libraries(pokox_publishing_atomic_publish_test PRIVATE poko_publishing_gate)
  set_target_properties(pokox_publishing_atomic_publish_test PROPERTIES CXX_EXTENSIONS OFF)
  add_test(NAME pokox_publishing_atomic_publish_test
    COMMAND pokox_publishing_atomic_publish_test)
  set_tests_properties(pokox_publishing_atomic_publish_test PROPERTIES TIMEOUT 30)

  add_executable(pokox_publishing_migration_graph_test
    server/publishing/tests/unit/migration_graph_test.cpp)
  target_link_libraries(pokox_publishing_migration_graph_test PRIVATE
    poko_publishing_release_registry)
  set_target_properties(pokox_publishing_migration_graph_test PROPERTIES CXX_EXTENSIONS OFF)
  add_test(NAME pokox_publishing_migration_graph_test
    COMMAND pokox_publishing_migration_graph_test)
  set_tests_properties(pokox_publishing_migration_graph_test PROPERTIES TIMEOUT 30)

  add_executable(pokox_publishing_manifest_cache_test
    server/publishing/tests/unit/manifest_cache_test.cpp)
  target_link_libraries(pokox_publishing_manifest_cache_test PRIVATE
    poko_publishing_release_registry)
  set_target_properties(pokox_publishing_manifest_cache_test PROPERTIES CXX_EXTENSIONS OFF)
  add_test(NAME pokox_publishing_manifest_cache_test
    COMMAND pokox_publishing_manifest_cache_test)
  set_tests_properties(pokox_publishing_manifest_cache_test PROPERTIES TIMEOUT 30)

  add_executable(pokox_publishing_revision_hotfix_test
    server/publishing/tests/unit/revision_hotfix_test.cpp)
  target_link_libraries(pokox_publishing_revision_hotfix_test PRIVATE poko_publishing_gate)
  set_target_properties(pokox_publishing_revision_hotfix_test PROPERTIES CXX_EXTENSIONS OFF)
  add_test(NAME pokox_publishing_revision_hotfix_test
    COMMAND pokox_publishing_revision_hotfix_test)
  set_tests_properties(pokox_publishing_revision_hotfix_test PROPERTIES TIMEOUT 30)

  # VER-16: WordKey KV cache invalidated by registry epoch.
  add_executable(pokox_publishing_word_key_cache_test
    server/publishing/tests/unit/word_key_cache_test.cpp)
  target_link_libraries(pokox_publishing_word_key_cache_test PRIVATE
    poko_publishing_release_registry)
  set_target_properties(pokox_publishing_word_key_cache_test PROPERTIES CXX_EXTENSIONS OFF)
  add_test(NAME pokox_publishing_word_key_cache_test
    COMMAND pokox_publishing_word_key_cache_test)
  set_tests_properties(pokox_publishing_word_key_cache_test PROPERTIES TIMEOUT 30)
endif()
