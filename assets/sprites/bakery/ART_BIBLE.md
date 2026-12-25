# Poko Bakery art bible

The Bakery is a warm, hand-built storybook patisserie. Its art should feel painted and tactile without losing the broad, blocky readability of PokoX. The SVG masters in `source/` are the source of truth; PNG files beside this document are runtime exports.

## Checkable visual rules

| Axis | Rule |
|---|---|
| Shape language | Rounded domes, chunky arches, thick timber and 1.2-1.5× oversized trim. Small asymmetry is intentional. No thin spikes or perfectly sterile geometry. |
| Value structure | Backgrounds stay in the middle 55% of the value range. Click targets use the darkest cocoa contour and the brightest cream or ember highlights. |
| Palette roles | Cream is surface and copy space; cocoa is outline; amber/orange means an action or reward; sage is environmental support only; red is not used for ordinary actions. |
| Lighting | Upper-left warm daylight is shared by every asset. The lit oven adds a lower-centre orange bounce but does not change the key direction. |
| Materials | Bread is soft and matte under glossy glaze. Stone is chalky. Timber has broad grain, not photo texture. UI chrome looks carved or enamelled, never plastic. |
| Edges | Hero props use a 4-8 px cocoa painted contour at 512 px. Environments have no outline. UI edges use two bevel bands plus a 1 px inner keyline. |
| Detail hierarchy | Highest detail sits on the bun glaze, oven mouth and button rim. Background centres remain quiet behind gameplay. |
| Scale | Bun must read at 72 px, oven at 160 px, counter icon at 24 px. Any detail invisible at the minimum size is decorative and may not carry meaning. |

## Layer and naming contract

Assets are grouped by rendering role:

- `environment/`: opaque backplates, always behind UI and props.
- `hero/`: transparent interactables with baked contact shadows.
- `fx/`: transparent foreground feedback, never required to understand state.
- `ui/`: nine-slice chrome with decoration contained inside the declared inset bands.

File names describe the role and state, such as `oven_lit.svg`, `button_press.svg` and `tab_active.svg`. Runtime export names remain stable because the `.ui.json` screens already reference them.

## Asset pipeline

```mermaid
flowchart LR
  subgraph Source[Editable SVG masters]
    E[environment]
    H[hero]
    F[fx]
    U[ui nine-slice]
  end
  E --> B[build_bakery_sprites.py]
  H --> B
  F --> B
  U --> B
  B --> P[Runtime PNG sprites]
  B --> M[manifest.json + SHA-256]
  B --> V[preview.png contact sheet]
  P --> S[Shop and Oven UI JSON]
```

The `Bakery asset build` workflow runs when a source SVG or the exporter changes. It validates the masters, generates every runtime PNG, refreshes the manifest hashes and commits only changed outputs. The bot-generated commit does not retrigger the workflow.

## Asset-specific direction

### Bun

The bun is the main click target. The silhouette is a broad domed roll rather than a circle. A thick caramel glaze pools over the crown with visible drips, sesame has directional highlights, and the lower crust carries flour and toasted edge variation. The strongest highlight is upper left; the contact shadow remains soft and low.

### Oven

The oven is built from individually varied limestone blocks around a dark arched mouth. The lit state adds logs, three nested flame values, ember specks and warm bounce on the lower stones. The unlit state replaces the fire with a timber door, iron hinges and a ring pull, so state is readable by silhouette and value, not colour alone.

### Bakery interior

The centre is kept calm for the clicker content. Architectural interest lives at the edges: a sunlit window, bread shelves, hanging copper pans, herb pots and heavy timber. The counter begins around 76% of the canvas height so controls can sit above it without fighting the scene.

### UI chrome

Cards are cream paper set into cocoa timber. Primary buttons are amber enamel with a bright top rim; pressed buttons invert the bevel and shift the face down. Selected tabs are cream and visually join the content surface. Progress fill uses both brighter value and an internal highlight, so it remains distinct in low saturation.

## Build and review

```bash
python -m pip install cairosvg pillow
python assets/sprites/scripts/build_bakery_sprites.py
```

The build validates XML and output dimensions, exports all PNGs, writes SHA-256 hashes into `manifest.json`, and rebuilds `preview.png`.

Review the result at 1280×720 and 960×540. Pass only when:

1. Bun and oven separate from the background in greyscale.
2. All nine-slice corners remain undistorted at the sizes used by both screens.
3. The bun still reads clearly at 72 px and the HUD icon at 24 px.
4. Lit and unlit ovens remain distinguishable with colour removed.
5. No source-only SVG path appears in the runtime `.ui.json` files.
