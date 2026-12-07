# Poko UI icon style

Every application UI icon (Studio, Client, Poko Mod) follows this system. The reference icon is `navigation/icon-viewport.svg`; check every new icon against it.

## Look

Small coloured objects that sit on the toolbar, in the spirit of Roblox Studio: chunky, cartoony, glossy and readable at 16 px. They are not line icons.

## Canvas

- `viewBox="0 0 24 24"`, exported at 16, 24, 32 and 48 px.
- Keep the artwork inside x 2–22. The top may go to y 2; the contact shadow sits at y 20–22.
- Isometric objects use a 2:1 slope (for example, a top face of `M12 3.6 19 7.4 12 11.2 5 7.4z`).

## Palette (fixed)

| Role | Colours |
|---|---|
| Outline | `#2A2140`, 0.7 stroke, round joins |
| Lit top face / action accent | gradient `#FFC98A` → `#FF8A3D` |
| Orange shade faces | `#E86F2A`, `#C85A1E`, `#B24E18` |
| Violet light face | gradient `#7C6CF0` → `#5A47D6` (or `#9F92F5` → `#6A58E2`) |
| Violet dark face | gradient `#5A47D6` → `#3B2CA6`, deepest `#2F2390` |
| Panel and paper bodies | gradient `#FFFFFF` → `#E4E0FB` |
| Muted UI details | `#C9C2F4`, `#9C93C8` |
| Highlight | `#FFFFFF` at 45–90% |

Orange always marks the thing the tool acts on: the selected node, the playhead, the button, the active check. Use one orange focus per icon.

## Construction rules

1. **Depth:** flat panels get a `#3B2CA6` offset back-plate (+1.2 px x and y). Isometric objects use a light left face and a dark right face.
2. **Highlight:** draw a white stroke at 45–55% along the top edge, or a white dot on round knobs.
3. **Contact shadow:** `<ellipse>` at about cy 21.3, fill `#2A2140`, opacity 0.16–0.18.
4. **Bold detail strokes:** draw a dark `#2A2140` stroke 1.0–1.3 px wider, then the coloured stroke on top. This keeps checks, brackets and arrows readable on both themes.
5. **Gradient ids:** every gradient id needs a unique two-letter icon prefix (`vp`, `pt`, `in`...), so inlined SVGs never clash.
6. **Colour:** no `currentColor` and no CSS variables. Each icon is self-coloured and works through `<img>`, sprites and rasterisers.

## Files

`studio/shared/icons/{navigation,action,status}/icon-<concept>.svg`. Open `_preview.html` to see every icon on light and dark themes at 16, 24 and 48 px.

| File | Concept |
|---|---|
| navigation/icon-project-tree.svg | Orange root block branching to violet child blocks |
| navigation/icon-viewport.svg | Glossy cube with an orange handle on a ground plane |
| navigation/icon-inspector.svg | Property panel with orange slider knobs and a toggle |
| navigation/icon-timeline.svg | Clip tracks with an orange playhead marker |
| navigation/icon-console.svg | Dark terminal with an orange prompt and cursor |
| navigation/icon-trust-inspector.svg | Violet shield with a check and an orange magnifier |
| navigation/icon-replay-debugger.svg | Rewind ring around a play disc |
| action/icon-ui-maker.svg | Layout window, orange button and pointer |
| action/icon-nine-slice.svg | Isometric tile cut into nine, with an orange centre slice |
| action/icon-mute-script.svg | Script page with a Mute `{ }` badge |
| action/icon-package-pkx.svg | Taped isometric parcel with a label |
| action/icon-publish-preflight.svg | Checklist clipboard with a launch rocket |
