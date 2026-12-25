#include "poko/shell/ui_screens.hpp"

#include "poko/studio/ui_binary.hpp"
#include "poko/studio/ui_document.hpp"

#include <filesystem>
#include <fstream>
#include <sstream>

namespace poko::shell {

UiScreens::UiScreens()
    : files_{"title.ui.json", "library.ui.json", "play_hud.ui.json", "pause.ui.json",
             "results.ui.json", "settings.ui.json"},
      theme_(render::arena_theme()) {}

const char* UiScreens::screen_name(ScreenId id) {
  switch (id) {
    case ScreenId::Title:
      return "title";
    case ScreenId::Library:
      return "library";
    case ScreenId::PlayHud:
      return "play";
    case ScreenId::Pause:
      return "pause";
    case ScreenId::Results:
      return "results";
    case ScreenId::Settings:
      return "settings";
    case ScreenId::Count:
      break;
  }
  return "title";
}

bool UiScreens::load(std::string_view ui_dir, std::string* out_error) {
  const std::filesystem::path dir(ui_dir);
  for (std::size_t i = 0; i < kScreenCount; ++i) {
    const std::filesystem::path path = dir / files_[i];
    std::ifstream file(path, std::ios::binary);
    if (!file) {
      if (out_error != nullptr) *out_error = "missing screen " + path.string();
      return false;
    }
    std::ostringstream stream;
    stream << file.rdbuf();
    const std::string json = stream.str();

    const studio::UiDocResult parsed = studio::parse_ui_document(json);
    if (!parsed.ok()) {
      if (out_error != nullptr) {
        const studio::UiDocError& error = *parsed.error;
        *out_error = files_[i] + ": parse error " + std::to_string(static_cast<int>(error.code)) +
                     " at " + error.path + ": " + error.detail;
      }
      return false;
    }

    const studio::BinaryDocument blob = studio::compile_document(parsed.document.root);
    render::PkuiPass& target = passes_[i];
    std::string load_error;
    if (!target.load_pkui(blob.bytes, &load_error)) {
      if (out_error != nullptr) *out_error = files_[i] + ": " + load_error;
      return false;
    }
    target.set_theme(theme_);
    (void)target.set_viewport(1280.0, 720.0);
  }
  loaded_ = true;
  return true;
}

void UiScreens::resize(int width, int height) {
  for (render::PkuiPass& pass : passes_) {
    (void)pass.set_viewport(static_cast<double>(width), static_cast<double>(height));
  }
}

render::PkuiPass& UiScreens::pass(ScreenId id) {
  return passes_[static_cast<std::size_t>(id)];
}

const render::PkuiPass& UiScreens::pass(ScreenId id) const {
  return passes_[static_cast<std::size_t>(id)];
}

render::UiRenderInputs UiScreens::inputs(ScreenId id, const render::FontAtlas& regular,
                                         const render::FontAtlas& strong) const {
  const render::PkuiPass& source = pass(id);
  return render::UiRenderInputs{
      source.layout(),       theme_,          regular,
      strong,                text,            ratio,
      std::string(source.focused_id()), std::string(source.hovered_id())};
}

}  // namespace poko::shell
