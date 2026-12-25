// SHL-15: draws the Rust shell's tessellated UI through an SDL_Renderer.
//
// The shell hands over premultiplied RGBA8 vertices plus per-batch texture
// ids and clip rects (poko_shell_ui_mesh). This class owns the SDL_Texture
// cache those ids name — the font atlas arrives through
// poko_shell_texture_delta on the first frame — and replays the batches in
// painting order on top of whatever the renderer has already drawn.
//
// Premultiplied blending is mandatory: egui tessellates with premultiplied
// alpha, and straight blending on premultiplied texels darkens every glyph
// edge into a halo.
#pragma once

#include <SDL3/SDL.h>

#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <vector>

struct PokoShell;

namespace poko::shell {

class UiCompositor {
public:
    UiCompositor() = default;
    ~UiCompositor();

    UiCompositor(const UiCompositor&) = delete;
    UiCompositor& operator=(const UiCompositor&) = delete;

    // Creates or replaces the textures the shell queued since the last call.
    // Returns false when a texture could not be created; the rest still apply.
    bool apply_texture_updates(SDL_Renderer* renderer, PokoShell* shell);

    // Draws the last frame's batches. Batches whose texture has not arrived
    // yet are skipped. Returns false when anything was skipped, so a caller
    // can log one first-frame warning instead of one per frame.
    bool draw(SDL_Renderer* renderer, PokoShell* shell);

    // Releases every texture. Call before destroying the renderer.
    void reset();

    std::size_t texture_count() const { return textures_.size(); }
    std::size_t last_batch_count() const { return last_batch_count_; }

private:
    std::unordered_map<std::uint64_t, SDL_Texture*> textures_;
    std::vector<SDL_Vertex> vertices_;
    std::vector<int> indices_;
    std::size_t last_batch_count_ = 0;
    bool reported_missing_ = false;
};

}  // namespace poko::shell
