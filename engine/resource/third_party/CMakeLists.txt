# Vendored asset-pipeline codecs (see THIRD_PARTY.md).
# Built as C / C++20 static libraries with upstream warnings suppressed so
# PokoX targets keep strict /W4 /WX without patching third-party sources.

function(poko_silence_third_party_warnings target)
  if(MSVC)
    target_compile_options(${target} PRIVATE /W0)
  else()
    target_compile_options(${target} PRIVATE -w)
  endif()
endfunction()

# ---------------------------------------------------------------------------
# 1. Basis Universal (transcoder + encoder)
# ---------------------------------------------------------------------------
add_library(poko_basis_transcoder STATIC
  basis_universal/transcoder/basisu_transcoder.cpp
  basis_universal/zstd/zstddeclib.c
)
target_include_directories(poko_basis_transcoder SYSTEM PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/basis_universal/transcoder
)
target_compile_definitions(poko_basis_transcoder PUBLIC
  BASISD_SUPPORT_KTX2=1
  BASISD_SUPPORT_KTX2_ZSTD=1
  BASISU_DISABLE_ANDROID_ASTC_DECOMP=1
)
target_compile_features(poko_basis_transcoder PUBLIC cxx_std_20)
set_target_properties(poko_basis_transcoder PROPERTIES CXX_EXTENSIONS OFF)
poko_silence_third_party_warnings(poko_basis_transcoder)

file(GLOB POKO_BASIS_ENCODER_SOURCES CONFIGURE_DEPENDS
  "${CMAKE_CURRENT_SOURCE_DIR}/basis_universal/encoder/*.cpp"
)
add_library(poko_basis_encoder STATIC
  ${POKO_BASIS_ENCODER_SOURCES}
  basis_universal/zstd/zstd.c
)
target_include_directories(poko_basis_encoder SYSTEM PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/basis_universal/encoder
  ${CMAKE_CURRENT_SOURCE_DIR}/basis_universal/zstd
)
target_link_libraries(poko_basis_encoder PUBLIC poko_basis_transcoder)
target_compile_definitions(poko_basis_encoder PUBLIC
  BASISU_NO_ITERATOR_DEBUG_LEVEL=1
)
target_compile_features(poko_basis_encoder PUBLIC cxx_std_20)
set_target_properties(poko_basis_encoder PROPERTIES CXX_EXTENSIONS OFF)
poko_silence_third_party_warnings(poko_basis_encoder)

# ---------------------------------------------------------------------------
# 2. FreeType (VER-2-14-3, FTL license)
# ---------------------------------------------------------------------------
add_library(poko_freetype STATIC
  freetype/src/autofit/autofit.c
  freetype/src/base/ftbase.c
  freetype/src/base/ftbbox.c
  freetype/src/base/ftbdf.c
  freetype/src/base/ftbitmap.c
  freetype/src/base/ftcid.c
  freetype/src/base/ftdebug.c
  freetype/src/base/ftfstype.c
  freetype/src/base/ftgasp.c
  freetype/src/base/ftglyph.c
  freetype/src/base/ftgxval.c
  freetype/src/base/ftinit.c
  freetype/src/base/ftmm.c
  freetype/src/base/ftotval.c
  freetype/src/base/ftpatent.c
  freetype/src/base/ftpfr.c
  freetype/src/base/ftstroke.c
  freetype/src/base/ftsynth.c
  freetype/src/base/ftsystem.c
  freetype/src/base/fttype1.c
  freetype/src/base/ftwinfnt.c
  freetype/src/bdf/bdf.c
  freetype/src/bzip2/ftbzip2.c
  freetype/src/cache/ftcache.c
  freetype/src/cff/cff.c
  freetype/src/cid/type1cid.c
  freetype/src/gzip/ftgzip.c
  freetype/src/lzw/ftlzw.c
  freetype/src/pcf/pcf.c
  freetype/src/pfr/pfr.c
  freetype/src/psaux/psaux.c
  freetype/src/pshinter/pshinter.c
  freetype/src/psnames/psnames.c
  freetype/src/raster/raster.c
  freetype/src/sdf/sdf.c
  freetype/src/sfnt/sfnt.c
  freetype/src/smooth/smooth.c
  freetype/src/svg/svg.c
  freetype/src/truetype/truetype.c
  freetype/src/type1/type1.c
  freetype/src/type42/type42.c
  freetype/src/winfonts/winfnt.c
)
target_include_directories(poko_freetype SYSTEM PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/freetype/include
)
target_compile_definitions(poko_freetype PRIVATE
  FT2_BUILD_LIBRARY
  _CRT_SECURE_NO_WARNINGS
)
poko_silence_third_party_warnings(poko_freetype)

# ---------------------------------------------------------------------------
# 3. msdfgen (v1.13.1, MIT license)
# ---------------------------------------------------------------------------
file(GLOB POKO_MSDFGEN_CORE_SOURCES CONFIGURE_DEPENDS
  "${CMAKE_CURRENT_SOURCE_DIR}/msdfgen/core/*.cpp"
)
add_library(poko_msdfgen STATIC
  ${POKO_MSDFGEN_CORE_SOURCES}
  msdfgen/ext/import-font.cpp
)
target_include_directories(poko_msdfgen SYSTEM PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/msdfgen
)
target_link_libraries(poko_msdfgen PUBLIC poko_freetype)
target_compile_definitions(poko_msdfgen PUBLIC
  MSDFGEN_PUBLIC=
  MSDFGEN_EXT_PUBLIC=
  MSDFGEN_USE_CPP11
)
target_compile_features(poko_msdfgen PUBLIC cxx_std_20)
set_target_properties(poko_msdfgen PROPERTIES CXX_EXTENSIONS OFF)
poko_silence_third_party_warnings(poko_msdfgen)
