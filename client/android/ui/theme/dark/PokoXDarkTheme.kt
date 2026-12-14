package com.pokox.client.ui.theme.dark

/**
 * Roblox-2026 shared design tokens — Android port (OD-1 D4).
 *
 * Canonical source: frontend/src/styles/tokens/roblox-2026.css.
 * Windows port: client/windows/bridge/poko-shell/src/theme.rs (Flat theme).
 * Keep all three in sync when retuning.
 */
object Roblox2026Theme {
    // Colors (sRGB)
    const val BG = 0xFF0A0A0B.toInt()
    const val SURFACE = 0xFF161618.toInt()
    const val SURFACE_ELEVATED = 0xFF1F1F23.toInt()
    const val BORDER = 0xFF2A2A2E.toInt()
    const val BORDER_HOVER = 0xFF3F3F46.toInt()
    const val TEXT = 0xFFF2F2F2.toInt()
    const val TEXT_MUTED = 0xFF9B9BA3.toInt()
    const val TEXT_DIM = 0xFF7C7C85.toInt()
    const val ACCENT = 0xFF00A2FF.toInt()
    const val ACCENT_HOVER = 0xFF33B5FF.toInt()
    const val ACCENT_GREEN = 0xFF00B06F.toInt()
    const val ACCENT_GREEN_HOVER = 0xFF00C47E.toInt()
    const val RED = 0xFFE53935.toInt()
    const val GOLD = 0xFFEAB308.toInt()

    // Radii (dp) — maps the web px scale 1:1
    const val RADIUS_CARD = 8
    const val RADIUS_SMALL = 6
    const val RADIUS_LARGE = 12

    // Type scale (sp) — 13/15/20/28
    const val TYPE_META = 13
    const val TYPE_BODY = 15
    const val TYPE_SECTION = 20
    const val TYPE_DISPLAY = 28
}
