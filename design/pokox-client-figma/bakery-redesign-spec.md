# Poko Bakery clicker UI redesign

Implementation spec for the GAME-01/GAME-02 Bakery clicker screens
(`assets/ui/bakery/shop.ui.json`, `assets/ui/bakery/oven.ui.json`). This stands
in for a Figma file: the layout is expressed directly in the shipped `.ui.json`
documents so it compiles through the C++ retained-mode runtime, and the
wireframe below is the visual reference.

## Problem with the original screens

- No background or framing; labels and the bun grid floated on the bare window
  color.
- Flat information hierarchy: the bun balance, oven level and bake progress were
  same-weight labels stacked by raw `offset.y` with no grouping.
- The bun shelf sat hard against the top-left with no tray, and the primary
  actions had no HUD context above them.

## Redesign principles

1. **Persistent HUD.** A bevelled header bar carries the title, the oven level
   (`level`) on the left and the bun balance (`buns`) with the `bun_icon` glyph
   on the right, so the player's two key numbers are always in the same place.
2. **Grouped navigation.** The three-tab `TabStrip` sits directly under the HUD
   as one band instead of floating at the top edge.
3. **Framed focus area.** A centred `shelf_card` / `oven_card` panel frames the
   bun shelf and the oven art, giving the main content a tray to live in.
4. **Clear primary action.** The bake / buy / upgrade buttons are large and
   anchored to the bottom edge, with a one-line hint explaining the loop.
5. **Painted backdrop.** `background_wide.png` is applied as the root panel's
   nine-slice so every screen reads as the bakery, not a blank form.

## Screen map

### Shop (`bakery_shop`)

| Region | Node | Layout |
|---|---|---|
| Backdrop | root `Panel` | `background_wide.png`, padding 16 |
| HUD | `hud` | Top, fill x 56; title + `level_label` (bind `level`) + `bun_icon` + `bun_count` (bind `buns`) |
| Tabs | `tabs` | Top, fill x 52, offset y 68; Shop / Oven / Upgrades |
| Shelf tray | `shelf_card` | Top, 560 x 300, offset y 134 |
| Bun shelf | `shelf` | Top, 520 x 260, offset y 150; `InventoryGrid` 4 cols x 8 bun slots, source `buns` |
| Hint | `hint` | Bottom, offset y 84 |
| Buy | `buy` | BottomLeft, 260 x 64, `clicked -> buy` |
| Upgrade | `upgrade` | BottomRight, 260 x 64, `clicked -> upgrade` |

### Oven (`bakery_oven`)

| Region | Node | Layout |
|---|---|---|
| Backdrop | root `Panel` | `background_wide.png`, padding 16 |
| HUD | `hud` | Top, fill x 56; same balance + level cluster |
| Tabs | `tabs` | Top, fill x 52, offset y 68; Oven / Shop / Upgrades |
| Bake progress | `bake_progress` | Top, 70% x 28, offset y 150, bind `clicks` |
| Oven frame | `oven_card` | TopRight, 280 x 300, offset y 210 |
| Oven art | `oven_art` | TopRight, 240 x 240, offset y 230, `oven.png` |
| Mechanic note | `rate_label` | Left, offset y 250 |
| Bake | `bake` | Bottom, 360 x 88, `clicked -> click` |

## Contract notes (why the layout is shaped this way)

`pokox_bakery_screens_test` pins the structure, so the redesign works within it:

- Root ids stay `bakery_shop` / `bakery_oven` with panel padding 16.
- `tabs`, `shelf`, `buy`, `upgrade` (shop) and `bake_progress`, `oven_art`,
  `bake` (oven) remain **direct children of the root panel**, because the test
  checks their boxes against the root content box. HUD-only labels
  (`bun_count`, `level_label`) may be nested since only their binds are checked.
- `tabs` carries no padding so each tab keeps full strip height and equal width.
- `oven_art` keeps `offset.x == 0` so its right edge stays flush at
  `root.width - 16`; the `oven_card` behind it is purely decorative.
- Only `buns`, `level`, `clicks` are bound, and no unknown keys are used, so
  binding resolution succeeds and parse warnings stay empty.

## Wireframe

```mermaid
flowchart LR
  subgraph OVEN["OVEN SCREEN - 1280 x 720"]
    direction TB
    OH["HUD: Poko Bakery - Bun balance - Oven level"]
    subgraph OM["GAMEPLAY WORKSPACE"]
      direction LR
      OC["BAKE PROGRESS + primary Bake a Bun action"]
      OU["OVEN FRAME: artwork, output, next upgrade"]
    end
    ON["BOTTOM: Bake a Bun"]
    OH --> OM --> ON
  end
  subgraph SHOP["SHOP SCREEN - 1280 x 720"]
    direction TB
    SH["HUD: Poko Bakery - Bun balance - Oven level"]
    subgraph SM["SHOP WORKSPACE"]
      direction LR
      SC["BUN SHELF: 4 x 2 tray of bun slots"]
      SU["HINT + Buy / Upgrade actions"]
    end
    SN["BOTTOM: Buy - Upgrade"]
    SH --> SM --> SN
  end
  OVEN ~~~ SHOP
```
