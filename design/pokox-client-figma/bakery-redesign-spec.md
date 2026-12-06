# Poko Bakery clicker UI redesign

Implementation reference for the GAME-01/GAME-02 Bakery clicker screens:

- `assets/ui/bakery/shop.ui.json`
- `assets/ui/bakery/oven.ui.json`

The visual plan was produced as a Mermaid wireframe, then implemented directly in PokoX's retained-mode `.ui.json` format. This avoids a Figma plugin dependency while keeping the screen hierarchy and dimensions reviewable in source control.

## Design goals

1. Put the player's bun balance and oven level in a persistent HUD.
2. Keep Shop, Oven and Upgrades navigation in the same position on both screens.
3. Give the bun shelf and oven art a framed focal area instead of leaving them on a bare canvas.
4. Make the primary clicker actions large and easy to target.
5. Preserve the existing Mute bindings, event handlers and automated layout contracts.
6. Fit both supported test viewports: 1280×720 and 960×540.

## Mermaid wireframe

```mermaid
flowchart TB
  subgraph SHOP["SHOP SCREEN"]
    direction TB
    S1["HUD bar 56px: title + oven level | bun icon + bun balance"]
    S2["Tab strip 52px: Shop / Oven / Upgrades"]
    S3["Centred tray 440x240 with 4x2 bun shelf of 100px square slots"]
    S4["Hint line: bake buns, spend them on upgrades"]
    S5["Buy 260x64 (bottom left) --- Upgrade 260x64 (bottom right)"]
    S1 --> S2 --> S3 --> S4 --> S5
  end
  subgraph OVEN["OVEN SCREEN"]
    direction TB
    O1["HUD bar 56px: title + oven level | bun icon + bun balance"]
    O2["Tab strip 52px: Oven / Shop / Upgrades"]
    O3["Bake progress bar 50% width + clicks readout"]
    O4["Oven plinth 208x248 with 208px oven art, pinned bottom right"]
    O5["Mechanic note, top left column"]
    O6["Bake 360x88 (bottom centre)"]
    O1 --> O2 --> O3 --> O5 --> O6
    O3 -.-> O4
  end
  SHOP ~~~ OVEN
```

## Shared shell

| Element | Anchor | Size | Purpose |
|---|---:|---:|---|
| Root panel | Viewport | Full viewport | Classic theme, 16 px padding and bakery background |
| HUD | Top | Fill × 56 | Persistent title, level and bun balance |
| Title | Left in HUD | 220 × 32 | `@game.bakery.title` |
| Level | Left in HUD, x +236 | 180 × 32 | `level` binding with localised label |
| Bun icon | Right in HUD, x +148 inward | 32 × 32 | Visual currency marker |
| Bun count | Right in HUD | 140 × 32 | `buns` binding with localised label |
| Tabs | Top, y +68 | Fill × 52 | Three equal navigation targets |

The HUD uses 16 px horizontal and 8 px vertical padding. At 960 px wide, the left group ends at x=448 and the right group starts at x=748, leaving a 300 px safety gap. The same shell is used on both screens to prevent the interface from shifting when the player changes tabs.

## Shop screen

| Element | Anchor | Size | Position/behaviour |
|---|---:|---:|---|
| Shelf card | Top | 440 × 240 | y +128, centred |
| Bun shelf | Top | 400 × 200 | y +148, centred inside the card |
| Bun slots | Grid | 100 × 100 at 960×540 | 4 columns × 2 rows |
| Hint | Bottom | 400 × 28 | 80 px above the content bottom |
| Buy | Bottom-left | 260 × 64 | Calls `buy` |
| Upgrade | Bottom-right | 260 × 64 | Calls `upgrade` |

At 960×540, the shelf card occupies y=144..384, the hint occupies y=416..444 and the action buttons occupy y=460..524. This leaves 32 px between the card and hint, and 16 px between the hint and buttons. The original redesign's shelf and hint overlap is therefore removed.

The `InventoryGrid` remains a direct child of the root because `pokox_bakery_screens_test` checks its root-relative bounds. Its 400×200 box produces eight equal 100 px square cells at the narrow test viewport.

## Oven screen

| Element | Anchor | Size | Position/behaviour |
|---|---:|---:|---|
| Bake progress | Top | 50% × 28 | y +138, bound to `clicks` |
| Oven plinth | Bottom-right | 208 × 248 | 80 px above content bottom |
| Oven art | Bottom-right | 208 × 208 | 100 px above content bottom |
| Mechanic note | Top-left | 400 × 64 | y +210 |
| Bake | Bottom | 360 × 88 | Calls `click` |

At 960×540, the mechanic note occupies y=226..290 and the Bake button occupies y=416..504, so they no longer overlap. The oven occupies the right column while the mechanic note stays in the left column. The oven art's right edge remains exactly 16 px from the viewport edge, preserving the existing automated contract.

The Bake button returns to the existing `@game.bakery.bake` key. New static labels also use `@game.bakery.*` keys rather than embedding English copy in the UI document.

## Preserved runtime contracts

- Root ids remain `bakery_shop` and `bakery_oven`.
- Root padding remains 16 px.
- Tabs, shelf, Buy, Upgrade, bake progress, oven art and Bake remain direct root children where required by the screen test.
- The shop shelf remains a four-column `InventoryGrid` with eight bun images and `listSource: "buns"`.
- State binds remain `buns`, `level` and `clicks`.
- Event handlers remain `buy`, `upgrade` and `click`.
- Existing sprite paths remain under `assets/sprites/bakery/`.
- No unsupported UI document fields were introduced.

## Visual language

The screens retain PokoX's classic bevel theme and use the existing painted bakery background. The intended hierarchy is:

1. Persistent economy and progression in the HUD.
2. Navigation directly below the HUD.
3. One strong visual focus area per screen.
4. Supporting guidance below or beside the focus area.
5. Large primary actions at the bottom edge.

This is a source-level design implementation. It has been checked against the layout solver's anchor rules and the existing screen-test assertions, but it still needs an actual renderer screenshot before pixel-level visual acceptance.
