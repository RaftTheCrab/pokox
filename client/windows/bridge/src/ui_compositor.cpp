// SHL-15: the SDL_Renderer side of the UI spine.
//
// Everything here exists because the PMES v1 export carried positions only.
// A UI needs three more things per vertex — a texture coordinate, a
// premultiplied colour, and the texture the run belongs to — plus the clip
// rect that bounds the run. poko_shell_ui_mesh supplies all of it; this file
// turns it into SDL_RenderGeometry calls.
#include "poko/shell/ui_compositor.hpp"

extern "C" {
#include "poko_shell.h"
}

#include <cstdio>
#include <cstring>

namespace poko::shell {
namespace {

SDL_BlendMode premultiplied_blend() { return SDL_BLENDMODE_BLEND_PREMULTIPLIED; }

}  // namespace

UiCompositor::~UiCompositor() { reset(); }

void UiCompositor::reset() {
    for (auto& [id, texture] : textures_) {
        (void)id;
        if (texture != nullptr) {
            SDL_DestroyTexture(texture);
        }
    }
    textures_.clear();
    vertices_.clear();
    indices_.clear();
    last_batch_count_ = 0;
    reported_missing_ = false;
}

bool UiCompositor::apply_texture_updates(SDL_Renderer* renderer, PokoShell* shell) {
    if (renderer == nullptr || shell == nullptr) {
        return false;
    }
    std::uint32_t update_count = 0;
    std::uint32_t pixel_count = 0;
    if (poko_shell_texture_delta(shell, nullptr, 0, &update_count, nullptr, 0,
                                 &pixel_count) != POKO_SHELL_OK) {
        return false;
    }
    if (update_count == 0) {
        return true;
    }

    std::vector<PokoTextureUpdate> updates(update_count);
    std::vector<std::uint8_t> pixels(pixel_count);
    std::uint32_t got_updates = 0;
    std::uint32_t got_pixels = 0;
    if (poko_shell_texture_delta(shell, updates.data(), update_count, &got_updates,
                                 pixels.data(), pixel_count, &got_pixels) !=
        POKO_SHELL_OK) {
        return false;
    }

    bool ok = true;
    for (std::uint32_t i = 0; i < got_updates; ++i) {
        const PokoTextureUpdate& update = updates[i];
        if (update.pixels_offset > got_pixels ||
            update.pixels_len > got_pixels - update.pixels_offset ||
            update.width == 0 || update.height == 0) {
            ok = false;
            continue;
        }
        SDL_Texture* texture = SDL_CreateTexture(
            renderer, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_STATIC,
            static_cast<int>(update.width), static_cast<int>(update.height));
        if (texture == nullptr) {
            ok = false;
            continue;
        }
        // egui's atlas is premultiplied; the blend mode has to match or the
        // glyph edges come out black.
        SDL_SetTextureBlendMode(texture, premultiplied_blend());
        SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
        if (!SDL_UpdateTexture(texture, nullptr, pixels.data() + update.pixels_offset,
                               static_cast<int>(update.width) * 4)) {
            SDL_DestroyTexture(texture);
            ok = false;
            continue;
        }
        auto existing = textures_.find(update.id);
        if (existing != textures_.end()) {
            SDL_DestroyTexture(existing->second);
            existing->second = texture;
        } else {
            textures_.emplace(update.id, texture);
        }
    }
    return ok;
}

bool UiCompositor::draw(SDL_Renderer* renderer, PokoShell* shell) {
    last_batch_count_ = 0;
    if (renderer == nullptr || shell == nullptr) {
        return false;
    }

    std::uint32_t vertex_count = 0;
    std::uint32_t index_count = 0;
    std::uint32_t draw_count = 0;
    float pixels_per_point = 1.0f;
    if (poko_shell_ui_mesh(shell, nullptr, 0, &vertex_count, nullptr, 0,
                           &index_count, nullptr, 0, &draw_count,
                           &pixels_per_point) != POKO_SHELL_OK) {
        return false;
    }
    if (vertex_count == 0 || index_count == 0) {
        // A successful drain is still required, or the frame is never
        // consumed and the next one tessellates on top of stale shapes.
        std::vector<PokoUiVertex> empty_vertices;
        std::vector<std::uint32_t> empty_indices;
        std::vector<PokoUiDraw> empty_draws;
        return poko_shell_ui_mesh(shell, empty_vertices.data(), 0, &vertex_count,
                                  empty_indices.data(), 0, &index_count,
                                  empty_draws.data(), 0, &draw_count,
                                  &pixels_per_point) == POKO_SHELL_OK;
    }

    std::vector<PokoUiVertex> shell_vertices(vertex_count);
    std::vector<std::uint32_t> shell_indices(index_count);
    std::vector<PokoUiDraw> draws(draw_count);
    std::uint32_t got_vertices = 0;
    std::uint32_t got_indices = 0;
    std::uint32_t got_draws = 0;
    if (poko_shell_ui_mesh(shell, shell_vertices.data(), vertex_count, &got_vertices,
                           shell_indices.data(), index_count, &got_indices,
                           draws.data(), draw_count, &got_draws,
                           &pixels_per_point) != POKO_SHELL_OK) {
        return false;
    }

    vertices_.resize(got_vertices);
    for (std::uint32_t i = 0; i < got_vertices; ++i) {
        const PokoUiVertex& in = shell_vertices[i];
        SDL_Vertex& out = vertices_[i];
        out.position.x = in.x;
        out.position.y = in.y;
        out.tex_coord.x = in.u;
        out.tex_coord.y = in.v;
        // Already premultiplied on the Rust side: no un-premultiply here.
        out.color.r = static_cast<float>(in.rgba & 0xFFu) / 255.0f;
        out.color.g = static_cast<float>((in.rgba >> 8) & 0xFFu) / 255.0f;
        out.color.b = static_cast<float>((in.rgba >> 16) & 0xFFu) / 255.0f;
        out.color.a = static_cast<float>((in.rgba >> 24) & 0xFFu) / 255.0f;
    }

    bool ok = true;
    std::size_t drawn = 0;
    for (std::uint32_t i = 0; i < got_draws; ++i) {
        const PokoUiDraw& batch = draws[i];
        auto found = textures_.find(batch.texture_id);
        if (found == textures_.end()) {
            ok = false;
            continue;
        }
        indices_.assign(shell_indices.begin() + batch.index_offset,
                        shell_indices.begin() + batch.index_offset + batch.index_count);
        if (indices_.empty()) {
            continue;
        }
        const SDL_Rect clip{
            static_cast<int>(batch.clip_min_x), static_cast<int>(batch.clip_min_y),
            static_cast<int>(batch.clip_max_x - batch.clip_min_x),
            static_cast<int>(batch.clip_max_y - batch.clip_min_y)};
        SDL_SetRenderClipRect(renderer, &clip);
        SDL_SetTextureBlendMode(found->second, premultiplied_blend());
        SDL_RenderGeometry(renderer, found->second, vertices_.data(),
                           static_cast<int>(vertices_.size()), indices_.data(),
                           static_cast<int>(indices_.size()));
        ++drawn;
    }
    SDL_SetRenderClipRect(renderer, nullptr);
    last_batch_count_ = drawn;

    if (!ok && !reported_missing_) {
        // The atlas lands on the first frame, so a miss then is expected.
        std::fprintf(stderr,
                     "ui_compositor: %zu of %u batches skipped — texture not "
                     "uploaded yet\n",
                     static_cast<std::size_t>(got_draws) - drawn, got_draws);
        reported_missing_ = true;
    }
    return ok;
}

}  // namespace poko::shell
