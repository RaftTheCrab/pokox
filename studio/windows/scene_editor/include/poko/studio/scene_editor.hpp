#pragma once

#include "poko/scene/scene.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace poko::studio {

// STU-min: Minimal scene editor session for the Dec 22 demo milestone.
// Manages a valid `poko::scene::Document` (always containing a root entity),
// supports placing/moving/removing objects, assigning a Mute rule module,
// undo/redo, and deterministic export to `.pkx` (canonical CBOR) + `.pkb`
// (declarative authority schema text).
struct EditorError {
  enum class Code : std::uint8_t {
    ok = 0,
    invalid_argument,
    not_found,
    cannot_remove_root,
    has_children,
    save_failed,
    io_failed,
  };

  Code code = Code::ok;
  std::string detail;

  [[nodiscard]] explicit operator bool() const noexcept {
    return code != Code::ok;
  }
};

struct ExportResult {
  std::vector<std::uint8_t> pkx_bytes;
  std::string pkb_schema_text;
  EditorError error;
};

struct RulePreviewResult {
  bool ok = false;
  std::int32_t score = 0;
  std::uint32_t ticks_run = 0;
  std::string error;
};

class SceneEditor {
 public:
  static constexpr std::size_t kMaxUndoDepth = 256;

  SceneEditor();

  // Resets the session to a fresh scene with a single root entity (id = 1).
  void reset(std::string root_name = "root");

  // Loads an existing `.pkx` document into the editor, clearing undo history.
  [[nodiscard]] EditorError load_pkx_bytes(std::string_view bytes);

  // Places a new entity under `parent_id` (default: document root) with a
  // mesh asset key and local transform. Returns the allocated entity id, or 0
  // on error (with `out_error` populated if non-null).
  [[nodiscard]] std::uint32_t place_object(
      std::string name,
      std::string mesh_key,
      const scene::Transform& transform = {},
      std::optional<std::uint32_t> parent_id = std::nullopt,
      EditorError* out_error = nullptr);

  // Updates an existing entity's local transform.
  [[nodiscard]] EditorError set_transform(std::uint32_t id,
                                          const scene::Transform& transform);

  // Assigns or clears the Mute rule module on an entity (or on the document
  // root when `id == document().root`). Passing an empty string clears it.
  [[nodiscard]] EditorError set_rule(std::uint32_t id, std::string rule_module);

  // Removes a non-root leaf entity (refuses if `id == root` or has children).
  [[nodiscard]] EditorError remove_object(std::uint32_t id);

  [[nodiscard]] bool can_undo() const noexcept { return !undo_stack_.empty(); }
  [[nodiscard]] bool can_redo() const noexcept { return !redo_stack_.empty(); }
  bool undo();
  bool redo();

  [[nodiscard]] const scene::Document& document() const noexcept { return doc_; }
  [[nodiscard]] const scene::Entity* find_entity(std::uint32_t id) const noexcept;

  // Exports deterministic `.pkx` bytes and matching `.pkb` schema text.
  // `pkb_seed` seeds the projected-hash table in the generated `.pkb`.
  [[nodiscard]] ExportResult export_scene(std::uint64_t pkb_seed = 1) const;

  // Writes `<stem>.pkx` and `<stem>.pkb` to `out_dir` (creating it if needed).
  [[nodiscard]] EditorError export_to_directory(
      const std::filesystem::path& out_dir,
      std::string_view stem,
      std::uint64_t pkb_seed = 1) const;

  // F-05: Compiles and executes `rule_source` (`fn tick(n: i32) -> i32`)
  // against the current Studio scene's entities over `ticks` ticks.
  [[nodiscard]] RulePreviewResult run_rule_preview(
      std::string_view rule_source,
      std::uint32_t ticks = 1) const;

 private:
  void push_undo();
  [[nodiscard]] std::uint32_t allocate_id() const noexcept;
  [[nodiscard]] scene::Entity* find_entity_mut(std::uint32_t id) noexcept;

  scene::Document doc_;
  std::vector<scene::Document> undo_stack_;
  std::vector<scene::Document> redo_stack_;
};

}  // namespace poko::studio
