//! SHL-12: 2008-style bevel and gloss widgets (`PokoBevelButton`,
//! `PokoGlossPanel`, `PokoTabStrip`, `PokoCard`, `PokoBadge`) driven by
//! `ThemeTokens`.

use egui::epaint::{Mesh, Vertex};
use egui::{Align2, Color32, FontId, Pos2, Rect, Response, Sense, Stroke, Ui, Vec2};

use crate::theme::ThemeTokens;

fn paint_vertical_gradient(ui: &Ui, rect: Rect, top: Color32, bottom: Color32) {
    let mut mesh = Mesh::default();
    let uv = Pos2::ZERO;
    mesh.vertices.push(Vertex { pos: rect.left_top(), uv, color: top });
    mesh.vertices.push(Vertex { pos: rect.right_top(), uv, color: top });
    mesh.vertices.push(Vertex { pos: rect.right_bottom(), uv, color: bottom });
    mesh.vertices.push(Vertex { pos: rect.left_bottom(), uv, color: bottom });
    mesh.indices.extend_from_slice(&[0, 1, 2, 0, 2, 3]);
    ui.painter().add(egui::Shape::mesh(mesh));
}

fn paint_bevel_border(ui: &Ui, rect: Rect, light: Color32, dark: Color32, width: f32) {
    let p = ui.painter();
    let inset = rect.shrink(0.5);
    p.line_segment([inset.left_bottom(), inset.left_top()], Stroke::new(width, light));
    p.line_segment([inset.left_top(), inset.right_top()], Stroke::new(width, light));
    p.line_segment([inset.right_top(), inset.right_bottom()], Stroke::new(width, dark));
    p.line_segment([inset.right_bottom(), inset.left_bottom()], Stroke::new(width, dark));
}

pub struct PokoBevelButton<'a> {
    label: &'a str,
    tokens: &'a ThemeTokens,
    size: Vec2,
    primary: bool,
}

impl<'a> PokoBevelButton<'a> {
    pub fn new(label: &'a str, tokens: &'a ThemeTokens) -> Self {
        Self {
            label,
            tokens,
            size: Vec2::new(88.0, 24.0),
            primary: false,
        }
    }

    pub fn with_size(mut self, width: f32, height: f32) -> Self {
        self.size = Vec2::new(width, height);
        self
    }

    pub fn primary(mut self, primary: bool) -> Self {
        self.primary = primary;
        self
    }

    pub fn show(self, ui: &mut Ui) -> Response {
        let (rect, response) = ui.allocate_exact_size(self.size, Sense::click());
        if ui.is_rect_visible(rect) {
            let (top, bottom, tl, br, text_col) = if response.is_pointer_button_down_on() {
                (
                    self.tokens.bg_widget_active,
                    self.tokens.bg_widget_active,
                    self.tokens.bevel_dark,
                    self.tokens.bevel_light,
                    self.tokens.text_primary,
                )
            } else if self.primary {
                let top_c = if response.hovered() {
                    self.tokens.accent
                } else {
                    self.tokens.accent.linear_multiply(0.9)
                };
                (
                    top_c,
                    self.tokens.accent.linear_multiply(0.75),
                    self.tokens.bevel_light,
                    self.tokens.bevel_dark,
                    Color32::WHITE,
                )
            } else if response.hovered() {
                (
                    self.tokens.bg_widget_hover,
                    self.tokens.gradient_bottom,
                    self.tokens.bevel_light,
                    self.tokens.accent,
                    self.tokens.text_primary,
                )
            } else {
                (
                    self.tokens.gradient_top,
                    self.tokens.gradient_bottom,
                    self.tokens.bevel_light,
                    self.tokens.bevel_dark,
                    self.tokens.text_primary,
                )
            };
            paint_vertical_gradient(ui, rect, top, bottom);
            paint_bevel_border(ui, rect, tl, br, self.tokens.stroke_width);
            ui.painter().text(
                rect.center(),
                Align2::CENTER_CENTER,
                self.label,
                FontId::proportional(12.0),
                text_col,
            );
        }
        response
    }
}

pub struct PokoGlossPanel<'a> {
    tokens: &'a ThemeTokens,
}

impl<'a> PokoGlossPanel<'a> {
    pub fn new(tokens: &'a ThemeTokens) -> Self {
        Self { tokens }
    }

    pub fn show<R>(self, ui: &mut Ui, add_contents: impl FnOnce(&mut Ui) -> R) -> R {
        let frame = egui::Frame::NONE
            .fill(self.tokens.bg_panel)
            .stroke(Stroke::new(self.tokens.stroke_width, self.tokens.bevel_dark))
            .inner_margin(8.0);
        frame
            .show(ui, |ui| {
                let header_rect = Rect::from_min_size(
                    ui.cursor().min,
                    Vec2::new(ui.available_width().max(64.0), 4.0),
                );
                paint_vertical_gradient(
                    ui,
                    header_rect,
                    self.tokens.gradient_top,
                    self.tokens.gradient_bottom,
                );
                add_contents(ui)
            })
            .inner
    }
}

pub struct PokoCard<'a> {
    tokens: &'a ThemeTokens,
    highlighted: bool,
}

impl<'a> PokoCard<'a> {
    pub fn new(tokens: &'a ThemeTokens, highlighted: bool) -> Self {
        Self { tokens, highlighted }
    }

    pub fn show<R>(self, ui: &mut Ui, add_contents: impl FnOnce(&mut Ui) -> R) -> R {
        let border = if self.highlighted {
            self.tokens.accent
        } else {
            self.tokens.bevel_dark
        };
        let frame = egui::Frame::NONE
            .fill(self.tokens.bg_widget)
            .stroke(Stroke::new(self.tokens.stroke_width, border))
            .inner_margin(8.0);
        frame.show(ui, add_contents).inner
    }
}

pub struct PokoBadge;

impl PokoBadge {
    pub fn show(ui: &mut Ui, text: &str, tokens: &ThemeTokens, accent: bool) {
        let bg = if accent { tokens.accent } else { tokens.gradient_bottom };
        let fg = if accent { Color32::WHITE } else { tokens.text_primary };
        egui::Frame::NONE
            .fill(bg)
            .stroke(Stroke::new(1.0, tokens.bevel_dark))
            .inner_margin(egui::Margin::symmetric(6, 2))
            .show(ui, |ui| {
                ui.label(egui::RichText::new(text).size(10.5).color(fg));
            });
    }
}

pub struct PokoTabStrip<'a> {
    tabs: &'a [&'a str],
    selected: &'a mut usize,
    tokens: &'a ThemeTokens,
}

impl<'a> PokoTabStrip<'a> {
    pub fn new(tabs: &'a [&'a str], selected: &'a mut usize, tokens: &'a ThemeTokens) -> Self {
        Self { tabs, selected, tokens }
    }

    pub fn show(self, ui: &mut Ui) {
        ui.horizontal(|ui| {
            for (idx, title) in self.tabs.iter().enumerate() {
                let is_active = idx == *self.selected;
                let (rect, resp) = ui.allocate_exact_size(Vec2::new(68.0, 22.0), Sense::click());
                if resp.clicked() {
                    *self.selected = idx;
                }
                if ui.is_rect_visible(rect) {
                    let (top, bottom) = if is_active {
                        (self.tokens.bg_panel, self.tokens.gradient_top)
                    } else {
                        (self.tokens.gradient_top, self.tokens.gradient_bottom)
                    };
                    paint_vertical_gradient(ui, rect, top, bottom);
                    paint_bevel_border(
                        ui,
                        rect,
                        if is_active { self.tokens.accent } else { self.tokens.bevel_light },
                        self.tokens.bevel_dark,
                        self.tokens.stroke_width,
                    );
                    ui.painter().text(
                        rect.center(),
                        Align2::CENTER_CENTER,
                        *title,
                        FontId::proportional(11.0),
                        if is_active { self.tokens.text_primary } else { self.tokens.text_muted },
                    );
                }
            }
        });
    }
}
