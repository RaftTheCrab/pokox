//! SHL-12: theme tokens for PokoX Windows shell (`Classic` 2008 bevel and
//! `Flat` modern). Zero corner rounding, 1 px bevel strokes, WCAG-legible
//! contrast, and deterministic `egui::Style` construction.
//!
//! OD-1 D4: the `Flat` theme is retuned to the shared Roblox-2026 palette
//! (canonical values: frontend/src/styles/tokens/roblox-2026.css; Android
//! port: client/android/ui/theme/dark/Roblox2026Theme.kt). Keep in sync.

use egui::{Color32, CornerRadius, Stroke, Style, Visuals};

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum ThemeKind {
    Classic = 0,
    Flat = 1,
}

#[derive(Clone, Copy, Debug, PartialEq)]
pub struct ThemeTokens {
    pub kind: ThemeKind,
    pub bg_panel: Color32,
    pub bg_widget: Color32,
    pub bg_widget_hover: Color32,
    pub bg_widget_active: Color32,
    pub gradient_top: Color32,
    pub gradient_bottom: Color32,
    pub bevel_light: Color32,
    pub bevel_dark: Color32,
    pub text_primary: Color32,
    pub text_muted: Color32,
    pub accent: Color32,
    pub stroke_width: f32,
}

impl ThemeTokens {
    pub const fn classic() -> Self {
        Self {
            kind: ThemeKind::Classic,
            bg_panel: Color32::from_rgb(236, 233, 216),
            bg_widget: Color32::from_rgb(225, 222, 206),
            bg_widget_hover: Color32::from_rgb(238, 244, 252),
            bg_widget_active: Color32::from_rgb(200, 214, 232),
            gradient_top: Color32::from_rgb(252, 252, 250),
            gradient_bottom: Color32::from_rgb(212, 208, 192),
            bevel_light: Color32::from_rgb(255, 255, 255),
            bevel_dark: Color32::from_rgb(128, 128, 120),
            text_primary: Color32::from_rgb(18, 18, 20),
            text_muted: Color32::from_rgb(80, 80, 84),
            accent: Color32::from_rgb(49, 106, 197),
            stroke_width: 1.0,
        }
    }

    pub const fn flat() -> Self {
        Self {
            kind: ThemeKind::Flat,
            // Roblox-2026 shared palette: bg #0a0a0b, surface #161618,
            // elevated #1f1f23, border #2a2a2e, text #f2f2f2 / muted #9b9ba3,
            // accent #00a2ff.
            bg_panel: Color32::from_rgb(10, 10, 11),
            bg_widget: Color32::from_rgb(22, 22, 24),
            bg_widget_hover: Color32::from_rgb(31, 31, 35),
            bg_widget_active: Color32::from_rgb(26, 26, 30),
            gradient_top: Color32::from_rgb(22, 22, 24),
            gradient_bottom: Color32::from_rgb(10, 10, 11),
            bevel_light: Color32::from_rgb(63, 63, 70),
            bevel_dark: Color32::from_rgb(42, 42, 46),
            text_primary: Color32::from_rgb(242, 242, 242),
            text_muted: Color32::from_rgb(155, 155, 163),
            accent: Color32::from_rgb(0, 162, 255),
            stroke_width: 1.0,
        }
    }

    pub const fn for_kind(kind: ThemeKind) -> Self {
        match kind {
            ThemeKind::Classic => Self::classic(),
            ThemeKind::Flat => Self::flat(),
        }
    }

    pub fn to_egui_style(&self) -> Style {
        let mut style = Style::default();
        let mut visuals = match self.kind {
            ThemeKind::Classic => Visuals::light(),
            ThemeKind::Flat => Visuals::dark(),
        };

        visuals.window_corner_radius = CornerRadius::ZERO;
        visuals.menu_corner_radius = CornerRadius::ZERO;
        visuals.panel_fill = self.bg_panel;
        visuals.window_fill = self.bg_panel;
        visuals.extreme_bg_color = self.bg_widget_active;
        visuals.override_text_color = Some(self.text_primary);
        visuals.window_stroke = Stroke::new(self.stroke_width, self.bevel_dark);

        let stroke = Stroke::new(self.stroke_width, self.bevel_dark);
        let accent_stroke = Stroke::new(self.stroke_width, self.accent);

        visuals.widgets.noninteractive.corner_radius = CornerRadius::ZERO;
        visuals.widgets.noninteractive.bg_fill = self.bg_panel;
        visuals.widgets.noninteractive.bg_stroke = stroke;
        visuals.widgets.noninteractive.fg_stroke = Stroke::new(1.0, self.text_primary);

        visuals.widgets.inactive.corner_radius = CornerRadius::ZERO;
        visuals.widgets.inactive.bg_fill = self.bg_widget;
        visuals.widgets.inactive.bg_stroke = stroke;
        visuals.widgets.inactive.fg_stroke = Stroke::new(1.0, self.text_primary);

        visuals.widgets.hovered.corner_radius = CornerRadius::ZERO;
        visuals.widgets.hovered.bg_fill = self.bg_widget_hover;
        visuals.widgets.hovered.bg_stroke = accent_stroke;
        visuals.widgets.hovered.fg_stroke = Stroke::new(1.0, self.text_primary);

        visuals.widgets.active.corner_radius = CornerRadius::ZERO;
        visuals.widgets.active.bg_fill = self.bg_widget_active;
        visuals.widgets.active.bg_stroke = accent_stroke;
        visuals.widgets.active.fg_stroke = Stroke::new(1.0, self.text_primary);

        visuals.widgets.open.corner_radius = CornerRadius::ZERO;
        visuals.widgets.open.bg_fill = self.bg_widget_hover;
        visuals.widgets.open.bg_stroke = accent_stroke;
        visuals.widgets.open.fg_stroke = Stroke::new(1.0, self.text_primary);

        style.visuals = visuals;
        style
    }
}
