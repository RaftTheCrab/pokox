# VER-01..03: glyph table, word validator and WordKey derivation.
# Include from the root CMakeLists.txt after the poko_publishing_release_registry
# block:  include(server/publishing/tests/ver_tests.cmake)
# These sources are portable C++20 and do not need the Windows-only registry.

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
