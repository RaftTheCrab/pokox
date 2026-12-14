# Vendored Third-Party Dependencies (`engine/resource/third_party`)

All asset-pipeline codecs are vendored in-tree at pinned upstream tags so deterministic builds do not depend on system or network package state.

| Library | Version / Tag | Pinned Commit SHA | License | Kept Subtrees |
|---|---|---|---|---|
| **Basis Universal** (`BinomialLLC/basis_universal`) | `v2_50` | `9bebe16726b3a61c8c213eeee3b7cffb462ef34e` | Apache-2.0 (`LICENSE`) | `transcoder/`, `encoder/`, `zstd/`, `LICENSE` |
| **FreeType** (`freetype/freetype`) | `VER-2-14-3` | `0a0221a1347e2f1e07c395263540026e9a0aa7c7` | FreeType License (`docs/FTL.TXT`, `LICENSE.TXT`) | `include/`, `src/`, `docs/FTL.TXT`, `LICENSE.TXT` |
| **msdfgen** (`Chlumsky/msdfgen`) | `v1.13.1` | `ec84cd53590bb114c5a7fa4fe7be5adafec6276a` | MIT (`LICENSE.txt`) | `core/`, `ext/`, `msdfgen.h`, `msdfgen-ext.h`, `LICENSE.txt` |

## Determinism & Integration Notes
- **Basis Universal:** Runtime `poko_resource` links the `transcoder/` (+ `zstd/`) sources for KTX2/Basis → BC7/ASTC/ETC2/RGBA8 transcoding. Studio / `tools/assetpack` uses `encoder/`.
- **FreeType:** Built under the FreeType License (FTL), not GPLv2.
- **msdfgen:** Used with FreeType (`ext/import-font.cpp`) to generate deterministic multi-channel SDF glyph atlases matching `sdf_font.hpp` (`AST-05`).
