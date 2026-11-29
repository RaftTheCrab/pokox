#include "poko/studio/scene_editor.hpp"

#include <algorithm>
#include <fstream>
#include <sstream>

namespace poko::studio {
namespace {

EditorError make_error(EditorError::Code code, std::string detail) {
  return EditorError{code, std::move(detail)};
}

bool is_valid_rule_name(std::string_view name) noexcept {
  if (name.empty() || name.size() > 128) return false;
  for (const unsigned char ch : name) {
    const bool ok = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
                    (ch >= '0' && ch <= '9') || ch == '_' || ch == '-' ||
                    ch == '/' || ch == '.';
    if (!ok) return false;
  }
  return true;
}

std::string sanitize_field_prefix(std::string_view name, std::uint32_t id) {
  std::string out = "ent_";
  out += std::to_string(id);
  if (!name.empty()) {
    out += '_';
    for (const unsigned char ch : name) {
      if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
          (ch >= '0' && ch <= '9') || ch == '_') {
        out.push_back(static_cast<char>(ch));
      } else {
        out.push_back('_');
      }
      if (out.size() >= 48) break;
    }
  }
  return out;
}

bool write_binary_file(const std::filesystem::path& path,
                       const std::uint8_t* data,
                       std::size_t size) {
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  if (!out) return false;
  if (size > 0) {
    out.write(reinterpret_cast<const char*>(data),
              static_cast<std::streamsize>(size));
  }
  return static_cast<bool>(out);
}

}  // namespace

SceneEditor::SceneEditor() {
  reset();
}

void SceneEditor::reset(std::string root_name) {
  doc_ = scene::Document{};
  doc_.root = 1;
  scene::Entity root;
  root.id = 1;
  root.name = root_name.empty() ? "root" : std::move(root_name);
  root.transform = scene::Transform{};
  doc_.entities.push_back(std::move(root));
  undo_stack_.clear();
  redo_stack_.clear();
}

EditorError SceneEditor::load_pkx_bytes(std::string_view bytes) {
  scene::Loaded loaded = scene::load(bytes);
  if (loaded.error) {
    return make_error(EditorError::Code::io_failed,
                      loaded.detail.empty() ? loaded.error.message()
                                            : loaded.detail);
  }
  doc_ = std::move(loaded.document);
  undo_stack_.clear();
  redo_stack_.clear();
  return {};
}

std::uint32_t SceneEditor::allocate_id() const noexcept {
  std::uint32_t max_id = 0;
  for (const auto& e : doc_.entities) {
    if (e.id > max_id) max_id = e.id;
  }
  return max_id + 1;
}

const scene::Entity* SceneEditor::find_entity(std::uint32_t id) const noexcept {
  for (const auto& e : doc_.entities) {
    if (e.id == id) return &e;
  }
  return nullptr;
}

scene::Entity* SceneEditor::find_entity_mut(std::uint32_t id) noexcept {
  for (auto& e : doc_.entities) {
    if (e.id == id) return &e;
  }
  return nullptr;
}

void SceneEditor::push_undo() {
  if (undo_stack_.size() >= kMaxUndoDepth) {
    undo_stack_.erase(undo_stack_.begin());
  }
  undo_stack_.push_back(doc_);
  redo_stack_.clear();
}

std::uint32_t SceneEditor::place_object(
    std::string name,
    std::string mesh_key,
    const scene::Transform& transform,
    std::optional<std::uint32_t> parent_id,
    EditorError* out_error) {
  const std::uint32_t target_parent = parent_id.value_or(doc_.root);
  if (!find_entity(target_parent)) {
    if (out_error) {
      *out_error = make_error(EditorError::Code::not_found,
                              "parent entity does not exist");
    }
    return 0;
  }
  if (doc_.entities.size() >= scene::kMaxEntities) {
    if (out_error) {
      *out_error = make_error(EditorError::Code::invalid_argument,
                              "scene entity limit reached");
    }
    return 0;
  }

  push_undo();

  scene::Entity entity;
  entity.id = allocate_id();
  entity.name = std::move(name);
  entity.parent = target_parent;
  entity.transform = transform;
  if (!mesh_key.empty()) {
    entity.mesh = std::move(mesh_key);
  }
  const std::uint32_t new_id = entity.id;
  doc_.entities.push_back(std::move(entity));
  if (out_error) *out_error = {};
  return new_id;
}

EditorError SceneEditor::set_transform(std::uint32_t id,
                                       const scene::Transform& transform) {
  scene::Entity* entity = find_entity_mut(id);
  if (!entity) {
    return make_error(EditorError::Code::not_found, "entity not found");
  }
  push_undo();
  entity->transform = transform;
  return {};
}

EditorError SceneEditor::set_rule(std::uint32_t id, std::string rule_module) {
  scene::Entity* entity = find_entity_mut(id);
  if (!entity) {
    return make_error(EditorError::Code::not_found, "entity not found");
  }
  if (!rule_module.empty() && !is_valid_rule_name(rule_module)) {
    return make_error(EditorError::Code::invalid_argument,
                      "rule module name contains invalid characters");
  }
  push_undo();
  if (rule_module.empty()) {
    entity->rule.reset();
  } else {
    entity->rule = std::move(rule_module);
  }
  return {};
}

EditorError SceneEditor::remove_object(std::uint32_t id) {
  if (id == doc_.root) {
    return make_error(EditorError::Code::cannot_remove_root,
                      "cannot remove root entity");
  }
  const auto it = std::find_if(doc_.entities.begin(), doc_.entities.end(),
                               [id](const scene::Entity& e) { return e.id == id; });
  if (it == doc_.entities.end()) {
    return make_error(EditorError::Code::not_found, "entity not found");
  }
  for (const auto& e : doc_.entities) {
    if (e.parent.has_value() && *e.parent == id) {
      return make_error(EditorError::Code::has_children,
                        "entity still has child entities");
    }
  }
  push_undo();
  doc_.entities.erase(it);
  return {};
}

bool SceneEditor::undo() {
  if (undo_stack_.empty()) return false;
  redo_stack_.push_back(std::move(doc_));
  doc_ = std::move(undo_stack_.back());
  undo_stack_.pop_back();
  return true;
}

bool SceneEditor::redo() {
  if (redo_stack_.empty()) return false;
  undo_stack_.push_back(std::move(doc_));
  doc_ = std::move(redo_stack_.back());
  redo_stack_.pop_back();
  return true;
}

ExportResult SceneEditor::export_scene(std::uint64_t pkb_seed) const {
  ExportResult result;
  scene::Saved saved = scene::save(doc_);
  if (saved.error) {
    result.error = make_error(
        EditorError::Code::save_failed,
        saved.detail.empty() ? saved.error.message() : saved.detail);
    return result;
  }
  result.pkx_bytes = std::move(saved.bytes);

  // Emit deterministic `.pkB` schema text in ascending entity id order.
  std::vector<const scene::Entity*> sorted;
  sorted.reserve(doc_.entities.size());
  for (const auto& e : doc_.entities) sorted.push_back(&e);
  std::sort(sorted.begin(), sorted.end(),
            [](const scene::Entity* a, const scene::Entity* b) {
              return a->id < b->id;
            });

  std::ostringstream pkb;
  pkb << "seed " << (pkb_seed == 0 ? 1 : pkb_seed) << '\n';
  pkb << "field scene.entity_count int ServerOwned bits=16 signed=false initial="
      << sorted.size() << '\n';
  pkb << "field scene.score int ServerOwned bits=32 signed=true initial=0\n";

  for (const scene::Entity* e : sorted) {
    if (e->id == doc_.root && !e->rule.has_value()) continue;
    const std::string prefix = sanitize_field_prefix(e->name, e->id);
    if (e->transform.has_value()) {
      constexpr double kScale = static_cast<double>(math::Fixed::kScale);
      const double x = static_cast<double>(e->transform->translation.x.raw()) / kScale;
      const double y = static_cast<double>(e->transform->translation.y.raw()) / kScale;
      const double z = static_cast<double>(e->transform->translation.z.raw()) / kScale;
      auto clamp_pos = [](double v) {
        if (v < -4096.0) return -4096.0;
        if (v > 4096.0) return 4096.0;
        return v;
      };
      pkb << "field " << prefix
          << ".x float Validated bits=16 min=-4096.0 max=4096.0 initial="
          << clamp_pos(x) << '\n';
      pkb << "field " << prefix
          << ".y float Validated bits=16 min=-4096.0 max=4096.0 initial="
          << clamp_pos(y) << '\n';
      pkb << "field " << prefix
          << ".z float Validated bits=16 min=-4096.0 max=4096.0 initial="
          << clamp_pos(z) << '\n';
    }
    if (e->rule.has_value()) {
      pkb << "field " << prefix
          << ".rule_active int ServerOwned bits=1 signed=false initial=1\n";
    }
  }
  result.pkb_schema_text = pkb.str();
  return result;
}

EditorError SceneEditor::export_to_directory(
    const std::filesystem::path& out_dir,
    std::string_view stem,
    std::uint64_t pkb_seed) const {
  if (stem.empty()) {
    return make_error(EditorError::Code::invalid_argument,
                      "export file stem cannot be empty");
  }
  ExportResult exported = export_scene(pkb_seed);
  if (exported.error) return exported.error;

  std::error_code ec;
  std::filesystem::create_directories(out_dir, ec);
  if (ec) {
    return make_error(EditorError::Code::io_failed, ec.message());
  }

  const std::filesystem::path pkx_path =
      out_dir / (std::string(stem) + ".pkx");
  const std::filesystem::path pkb_path =
      out_dir / (std::string(stem) + ".pkb");

  if (!write_binary_file(pkx_path, exported.pkx_bytes.data(),
                         exported.pkx_bytes.size())) {
    return make_error(EditorError::Code::io_failed,
                      "failed writing " + pkx_path.string());
  }
  if (!write_binary_file(
          pkb_path,
          reinterpret_cast<const std::uint8_t*>(exported.pkb_schema_text.data()),
          exported.pkb_schema_text.size())) {
    return make_error(EditorError::Code::io_failed,
                      "failed writing " + pkb_path.string());
  }
  return {};
}

}  // namespace poko::studio
