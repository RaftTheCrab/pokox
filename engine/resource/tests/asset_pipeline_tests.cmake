# AST-02, AST-03, AST-05, AST-06 and AST-08 acceptance targets.
#
# Every module registered here is header-only with no link dependencies, so
# the targets build without poko_resource. Include this file once from the
# root CMakeLists.txt, anywhere after the project() call:
#   include(engine/resource/tests/asset_pipeline_tests.cmake)

function(poko_add_asset_pipeline_test target source)
  add_executable(${target} ${source})
  target_include_directories(${target} PRIVATE engine/resource/include)
  target_compile_features(${target} PRIVATE cxx_std_20)
  set_target_properties(${target} PROPERTIES CXX_EXTENSIONS OFF)
  add_test(NAME ${target} COMMAND ${target})
  set_tests_properties(${target} PROPERTIES TIMEOUT 30)
endfunction()

# AST-02: Basis/KTX2 import plan and Vulkan/GL-ES transcode parity.
poko_add_asset_pipeline_test(pokox_asset_basis_texture_test
  engine/resource/tests/unit/basis_texture_test.cpp)

# AST-03: Opus stream-versus-decode policy and decoded-audio budget.
poko_add_asset_pipeline_test(pokox_asset_opus_audio_test
  engine/resource/tests/unit/opus_audio_test.cpp)

# AST-05: deterministic SDF atlas and CJK glyph subsetting.
poko_add_asset_pipeline_test(pokox_asset_sdf_font_test
  engine/resource/tests/unit/sdf_font_test.cpp)

# AST-06: CID chunk table, scene-tag selection and download order.
poko_add_asset_pipeline_test(pokox_asset_chunk_table_test
  engine/resource/tests/unit/chunk_table_test.cpp)

# AST-08: CDN immutability, cross-game CID dedupe and GC tracking.
poko_add_asset_pipeline_test(pokox_asset_cdn_cache_test
  engine/resource/tests/unit/cdn_cache_test.cpp)
