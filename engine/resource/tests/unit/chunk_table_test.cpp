// AST-06 acceptance: "Scene tags work" - a scene fetches its own chunks plus
// the globals, in a deterministic order, and a shared chunk is listed once.
#include "poko/resource/chunk_table.hpp"

#include <cstdio>
#include <string>
#include <vector>

namespace {
int failures = 0;
#define CHECK(cond) do { if (!(cond)) { \
  std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); ++failures; \
} } while (0)

using namespace poko::resource;

// Deterministic 64-hex cid from a small integer.
std::string cid(unsigned n) {
  static constexpr char digits[] = "0123456789abcdef";
  std::string out(64, '0');
  for (int i = 63; i >= 56; --i) {
    out[static_cast<std::size_t>(i)] = digits[n & 0xfu];
    n >>= 4;
  }
  return out;
}
}  // namespace

int main() {
  // --- ACCEPTANCE: scene tags select the right chunks -------------------
  {
    ChunkTable table;
    // Shared UI kit, untagged: global, every scene gets it.
    CHECK(table.add(cid(1), ChunkType::texture, 2 << 20, {}, ChunkPriority::critical).ok());
    // Font subset used by two scenes.
    CHECK(table.add(cid(2), ChunkType::font, 512 << 10, {"lobby"}, ChunkPriority::high).ok());
    // Lobby-only art.
    CHECK(table.add(cid(3), ChunkType::texture, 4 << 20, {"lobby"}).ok());
    // Arena-only art and audio.
    CHECK(table.add(cid(4), ChunkType::texture, 6 << 20, {"arena"}).ok());
    CHECK(table.add(cid(5), ChunkType::audio, 1 << 20, {"arena"}, ChunkPriority::low).ok());

    const auto lobby = table.select_scene("lobby");
    CHECK(lobby.size() == 3);  // global UI kit + font + lobby art
    const auto arena = table.select_scene("arena");
    CHECK(arena.size() == 3);  // global UI kit + arena art + arena audio

    // A lobby fetch never pulls arena-exclusive bytes.
    for (const ChunkEntry& entry : lobby) {
      CHECK(entry.cid != cid(4) && entry.cid != cid(5));
    }
    // An unknown scene still gets the globals, and only those.
    const auto unknown = table.select_scene("credits");
    CHECK(unknown.size() == 1 && unknown[0].cid == cid(1));

    CHECK(table.scene_bytes("lobby") == (2u << 20) + (512u << 10) + (4u << 20));
    const auto scenes = table.scenes();
    CHECK(scenes.size() == 2 && scenes[0] == "arena" && scenes[1] == "lobby");
  }

  // --- A shared chunk is stored once and belongs to both scenes ---------
  {
    ChunkTable table;
    CHECK(table.add(cid(7), ChunkType::font, 300 << 10, {"lobby"}, ChunkPriority::normal).ok());
    const AddResult again =
        table.add(cid(7), ChunkType::font, 300 << 10, {"arena"}, ChunkPriority::critical);
    CHECK(again.ok() && again.deduped);

    CHECK(table.size() == 1);
    CHECK(table.dedupe_hits() == 1);
    CHECK(table.bytes_saved() == (300u << 10));
    CHECK(table.total_bytes() == (300u << 10));  // counted once, not twice

    const ChunkEntry* entry = table.find(cid(7));
    CHECK(entry != nullptr);
    CHECK(entry->scene_tags.size() == 2);
    CHECK(entry->scene_tags.count("lobby") == 1 && entry->scene_tags.count("arena") == 1);
    // The stronger priority from the second reference wins.
    CHECK(entry->priority == ChunkPriority::critical);
    CHECK(table.select_scene("lobby").size() == 1);
    CHECK(table.select_scene("arena").size() == 1);
  }

  // --- A failed duplicate merge leaves the row untouched ----------------
  {
    ChunkTable table;
    std::vector<std::string> first;
    for (std::size_t i = 0; i < kMaxSceneTagsPerChunk; ++i) {
      first.push_back("a" + std::to_string(i));
    }
    CHECK(table.add(cid(60), ChunkType::data, 128, first, ChunkPriority::low).ok());
    // Already at the 64-tag cap; one new tag would make 65.
    const AddResult over =
        table.add(cid(60), ChunkType::data, 128, {"extra"}, ChunkPriority::critical);
    CHECK(over.error == ChunkError::too_many_tags && !over.deduped);
    const ChunkEntry* row = table.find(cid(60));
    CHECK(row != nullptr);
    CHECK(row->scene_tags.size() == kMaxSceneTagsPerChunk);
    CHECK(row->scene_tags.count("extra") == 0);
    CHECK(row->priority == ChunkPriority::low);  // not upgraded by a failed add
    CHECK(table.dedupe_hits() == 0 && table.bytes_saved() == 0);
    // Re-adding tags it already has is still fine at the cap.
    CHECK(table.add(cid(60), ChunkType::data, 128, {"a0"}).deduped);
  }

  // --- A global chunk stays global when re-added with a tag -------------
  {
    ChunkTable table;
    CHECK(table.add(cid(8), ChunkType::script, 4096, {}).ok());
    CHECK(table.add(cid(8), ChunkType::script, 4096, {"lobby"}).deduped);
    CHECK(table.find(cid(8))->is_global());
    CHECK(table.select_scene("anything").size() == 1);

    // A tagged chunk re-added untagged becomes global.
    CHECK(table.add(cid(9), ChunkType::mesh, 8192, {"arena"}).ok());
    CHECK(!table.find(cid(9))->is_global());
    CHECK(table.add(cid(9), ChunkType::mesh, 8192, {}).deduped);
    CHECK(table.find(cid(9))->is_global());
  }

  // --- Deterministic download order -------------------------------------
  {
    ChunkTable table;
    CHECK(table.add(cid(20), ChunkType::texture, 9000, {"s"}, ChunkPriority::low).ok());
    CHECK(table.add(cid(21), ChunkType::scene, 100, {"s"}, ChunkPriority::critical).ok());
    CHECK(table.add(cid(22), ChunkType::audio, 500, {"s"}, ChunkPriority::normal).ok());
    CHECK(table.add(cid(23), ChunkType::mesh, 300, {"s"}, ChunkPriority::normal).ok());
    // Same priority and same size as cid(23): cid breaks the tie.
    CHECK(table.add(cid(24), ChunkType::mesh, 300, {"s"}, ChunkPriority::normal).ok());
    CHECK(table.add(cid(25), ChunkType::font, 50, {"s"}, ChunkPriority::high).ok());

    const auto order = table.download_order("s");
    CHECK(order.size() == 6);
    CHECK(order[0].cid == cid(21));  // critical
    CHECK(order[1].cid == cid(25));  // high
    CHECK(order[2].cid == cid(23));  // normal, 300, lower cid
    CHECK(order[3].cid == cid(24));  // normal, 300, higher cid
    CHECK(order[4].cid == cid(22));  // normal, 500
    CHECK(order[5].cid == cid(20));  // low

    // Repeat runs give the same sequence.
    const auto again = table.download_order("s");
    for (std::size_t i = 0; i < order.size(); ++i) CHECK(order[i].cid == again[i].cid);
  }

  // --- Rejections --------------------------------------------------------
  {
    ChunkTable table;
    CHECK(table.add("short", ChunkType::data, 10, {}).error == ChunkError::invalid_cid);
    CHECK(table.add(std::string(64, 'Z'), ChunkType::data, 10, {}).error ==
          ChunkError::invalid_cid);
    CHECK(table.add(cid(30), ChunkType::data, 0, {}).error == ChunkError::invalid_size);
    CHECK(table.add(cid(30), ChunkType::data, kMaxChunkBytes + 1, {}).error ==
          ChunkError::invalid_size);
    CHECK(table.add(cid(30), ChunkType::data, 10, {""}).error == ChunkError::invalid_scene_tag);
    CHECK(table.size() == 0);

    // Same cid, different bytes claimed: hard error, table unchanged.
    CHECK(table.add(cid(31), ChunkType::texture, 1000, {}).ok());
    CHECK(table.add(cid(31), ChunkType::texture, 2000, {}).error ==
          ChunkError::conflicting_entry);
    CHECK(table.add(cid(31), ChunkType::audio, 1000, {}).error ==
          ChunkError::conflicting_entry);
    CHECK(table.find(cid(31))->size == 1000);
    CHECK(table.find(cid(31))->type == ChunkType::texture);

    std::vector<std::string> many(kMaxSceneTagsPerChunk + 1, "tag");
    for (std::size_t i = 0; i < many.size(); ++i) many[i] = "tag" + std::to_string(i);
    CHECK(table.add(cid(32), ChunkType::data, 10, many).error == ChunkError::too_many_tags);
  }

  // --- The 2,000-chunk cap -----------------------------------------------
  {
    ChunkTable table;
    for (unsigned i = 0; i < kMaxChunksPerGame; ++i) {
      CHECK(table.add(cid(1000 + i), ChunkType::data, 64, {"s"}).ok());
    }
    CHECK(table.size() == kMaxChunksPerGame);
    CHECK(table.add(cid(99999), ChunkType::data, 64, {"s"}).error == ChunkError::table_full);
    // A dedupe of an existing cid still works at the cap.
    CHECK(table.add(cid(1000), ChunkType::data, 64, {"other"}).deduped);
    CHECK(table.size() == kMaxChunksPerGame);
  }

  // --- Canonical rows are cid-ordered -----------------------------------
  {
    ChunkTable table;
    CHECK(table.add(cid(5), ChunkType::data, 10, {}).ok());
    CHECK(table.add(cid(1), ChunkType::data, 10, {}).ok());
    CHECK(table.add(cid(3), ChunkType::data, 10, {}).ok());
    const auto rows = table.rows();
    CHECK(rows.size() == 3);
    CHECK(rows[0].cid == cid(1) && rows[1].cid == cid(3) && rows[2].cid == cid(5));
  }

  if (failures) {
    std::fprintf(stderr, "%d check(s) failed\n", failures);
    return 1;
  }
  std::puts("AST-06 chunk packer: scene tags work");
  return 0;
}
