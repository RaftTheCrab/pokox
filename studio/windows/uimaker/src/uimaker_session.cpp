#include "poko/studio/uimaker_session.hpp"

namespace poko::studio {

bool UiMakerSession::apply_ui_json(std::string_view ui_json,
                                   std::vector<StateEntry> state_updates,
                                   LayoutRect viewport,
                                   std::string* error) {
  if (error) error->clear();

  const UiDocResult parsed = parse_ui_document(ui_json);
  if (!parsed.ok()) {
    if (error && parsed.error.has_value()) {
      *error = parsed.error->path + ": " + parsed.error->detail;
    }
    return false;
  }

  HotReloadPatch patch;
  patch.root = parsed.document.root;
  patch.state = std::move(state_updates);

  const HotReloadResult hr = hot_reload_.apply(patch, viewport);
  if (!hr.ok()) {
    if (error && hr.error.has_value()) {
      *error = hr.error->path + ": " + hr.error->detail;
    }
    return false;
  }

  pkui_ = compile_document(hot_reload_.root());
  return !pkui_.bytes.empty();
}

}  // namespace poko::studio
