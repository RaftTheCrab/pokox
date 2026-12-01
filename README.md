# Project Poko (PokoX)

![PokoX](PokoX.jpg)

**Project Poko** is a 3D game platform and creation kit for Windows and Android. Players use **PokoX** to launch and play games, creators use **Poko Studio** to build and publish them, moderators use **Poko Mod** to review reports and replays, and everything runs on **Mute**—a deterministic scripting language where client prediction and server authority share the same code.

## Contents

- [Applications](#applications) — [PokoX](#pokox) · [Poko Studio](#poko-studio) · [Poko Mod](#poko-mod)
- [Mute](#mute)
- [Player Features](#player-features)
- [Developer Features](#developer-features)
- [How It Works](#how-it-works)
- [Building from Source](#building-from-source)
- [Project Layout](#project-layout)
- [Third-Party Libraries & Credits](#third-party-libraries--credits)
- [License](#license)

| Application | Who it's for | Platforms | What it does |
|---|---|---|---|
| **PokoX** | Players | Windows, Android | Game launcher, `.pkx` chunk streaming, offline play, multiplayer client |
| **Poko Studio** | Creators | Windows, Android | Visual UI Maker, asset packager, Mute editor/debugger, publishing preflight |
| **Poko Mod** | Moderators | Windows | Live server/session browser, `.pkB` replay viewer, dual-vote case management |

---

## Applications

### PokoX
The player client for browsing, downloading, and playing games.

- **Native Windows and Android shells**: Shared C++20 engine core paired with a Rust `egui` shell on Windows and a Kotlin/Jetpack Compose shell on Android, styled after classic 2008 desktop software.
- **Fast installs and offline play**: Games ship as signed `.pkx` packages split into content-addressed chunks. Only the chunks needed for the first scene download at launch; cached games remain playable offline in single-player, and local saves sync when you reconnect.
- **Poko avatar**: Players control **Poko** (`assets/characters/Poko.blend`), a blocky R6-style character with 20 attachment points, swappable face decals, and four animation clips (`Idle`, `Walk`, `Run`, `Wave`).
- **Suspend and resume**: Putting an Android phone or laptop to sleep freezes the simulation tick, snapshots state locally, and reconnects within a 30-second window on wake.

### Poko Studio

![Poko Studio](Poko%20Studio.jpg)

The creator toolset for building, testing, and shipping games to PokoX.

- **Visual UI Maker**: Build responsive, resolution-independent menus and HUDs in `.ui.json` with a deterministic layout solver, 9-slice styling, and live bindings to game state. UI markup stays separate from code.
- **Asset packaging**: Convert 3D models, textures, and scenes into deduplicated, signed `.pkx` bundles.
- **Mute workflow**: Write scripts alongside scenes with built-in compilation, determinism checks, capability audits, and a debug console.
- **Preflight checks**: Verify bytecode, `.pkB` schemas, lockfiles, and sandbox tick execution locally before uploading a release.

```json
{
  "id": "shopPanel",
  "type": "Panel",
  "layout": { "anchor": "Center", "width": 480, "height": "72%", "minWidth": 320 },
  "style": { "theme": "default", "bevel": true, "padding": 8 },
  "children": [
    { "id": "title", "type": "Label", "text": "@game.shop.title", "font": "heading" },
    { "id": "itemGrid", "type": "InventoryGrid", "columns": 5, "bind": "items" },
    { "id": "buyBtn", "type": "BevelButton", "text": "@game.shop.buy",
      "events": { "onClick": "buySelected" } }
  ]
}
```

### Poko Mod
A Windows-only moderation dashboard for reviewing live games and player reports.

- **Live drill-down**: Browse active games, server slots, sessions, and player states in real time.
- **Replay viewer**: Scrub through compressed tick replays decoded with the exact `.pkB` schema used by the server authority—inspecting field changes, rule results, event markers, and client-vs-authority hash mismatches.
- **Two-person sign-off**: Warnings, mutes, bans, takedowns, and payout holds require two separate moderators using single-use, device-bound HMAC keys.
- **Appeals**: Players receive a reason code and can appeal within 30 days. Every action and reversal goes into an append-only audit log.

---

## Mute

![Mute](Mute.webp)

**Mute** is a statically typed, sandboxed scripting language and register VM built specifically for PokoX games.

- **One codebase for client and server**: Mark variables with `@state`, replication rules with `@replicate`, and handlers with `@on(...)` or `@every(...)` instead of maintaining separate client and server scripts.
- **No `null` or silent failures**: Uses `option<T>` (`some`/`none`) and `result<T, E>` (`ok`/`err` with `?` propagation), immutable `let` bindings by default, and explicit capability permissions (`net`, `ui`, `storage`, `asset`, `physics`).
- **Deterministic across hardware**: Uses deterministic math, seeded RNG (`xorshift128+`), ordered B-tree maps (`map<K, V>`), and tick-based timing so x86_64 and ARM64 devices produce identical simulation hashes.
- **Game types built in**: Includes `vec2/3/4`, `mat4`, `quat`, `entity`, `body`, `asset<T>`, and `ui.Node`, plus `async`/`await` message passing.

```rust
package "com.poko.hub" version "SecretV1?"
allow: net, ui, storage, asset

struct Item { id: u32, name: string, price: u32 }
enum ShopError { Insufficient, SoldOut, InvalidId }

@state var balance: u32 = 1500
@state var items: array<Item> = []

@on(BuyPressed) fn buy(id: u32) -> result<Unit, ShopError> {
  let item = market.lookup(id).ok_or(InvalidId)?
  guard balance >= item.price else { return err(Insufficient) }
  balance -= item.price
  items.push(item)
  ui.toast("Bought {item.name}")
  return ok(())
}

@every(0.1) fn refresh() {
  ui.bind("balance", balance)
  @replicate(balance, Target.Others)
}
```

---

## Player Features

- **Account & Device Security**: Accounts bind to device keypairs (up to five devices per account), with OTP step-up verification for sensitive actions and impossible-travel session checks.
- **Deduplicated Downloads**: Content-addressed chunks share common assets across games and updates, verified by SHA-256 inside an 8 GB LRU cache.
- **Pokoins (Virtual Economy)**: A reputation-only currency backed by a double-entry ledger—no real money enters or leaves the platform. Players earn weekly grants, creators earn play payouts verified by activity-proof challenges, and games can issue shares that pay pro-rata dividends from a 15% marketplace tax pool.
- **Localization & Accessibility**: Interactive UI widgets expose accessibility nodes automatically, with full CLDR plural rules, right-to-left (RTL) layout flipping, and SDF font fallback chains.

---

## Developer Features

- **Built-in UI Widget Library**: Includes A-tier controls (`Panel`, `BevelButton`, `GlossInput`, `InventoryGrid`, `TabStrip`, `Dialog`) and AA-tier controls (`RichText`, `TreeView`, `SplitPane`, `ColorPicker`, `Graph`, `ToastArea`) with compile-time checking against Mute `@state` fields.
- **Word-Based Versioning**: Releases are named with memorable words (such as `publish`, `SecretV1?`, or `WobblyMango`) tracked in an append-only registry, allowing instant rollbacks and hotfix revisions without deleting history.
- **Automated Release Gates**: Every upload runs through signature verification, bytecode-to-source recompile checks, malware/archive-bomb scanning, and a 1,000-tick sandbox test. Clean updates with default capabilities clear Tier 0 review automatically.
- **Declarative Authority Rules (`.pkB`)**: Define state encodings, ownership policies, and fixed-cost validation rules so the server authority checks player inputs and projected-state hashes automatically.
- **Flexible Hosting**: Run sessions on on-demand Edgegap containers, connect your own dedicated servers (BYO), or contribute capacity with donated community nodes.

---

## How It Works

### Platform Topology

```mermaid
flowchart LR
    subgraph Clients["Client Applications"]
        PX["PokoX Client\n(Windows & Android)"]
        PS["Poko Studio\n(Creator Suite)"]
        PM["Poko Mod\n(Moderation Dashboard)"]
    end

    subgraph Edge["Edge & Routing"]
        CW["Cloudflare Workers\n(Auth, Rate Limits, Routing)"]
        DO["Cloudflare Durable Objects\n(Lobbies, Presence, Chat)"]
    end

    subgraph Core["Platform Backend & Storage"]
        AUTH["Platform Authority\n(Accounts, Ledger, Publishing)"]
        PG[("PostgreSQL\nUsers, Ledger, Cases")]
        D1[("Cloudflare D1\nReleases & Slots")]
        R2[("Cloudflare R2\n.pkx Chunks & Replays")]
        VK[("Valkey / Redis\nQueues & Presence")]
    end

    subgraph Sessions["Game Session Pool"]
        EG["Edgegap Containers\n(On-Demand)"]
        BYO["Developer BYO Servers"]
        DN["Donated Community Nodes"]
    end

    PX --> CW
    PS --> CW
    PM --> CW
    CW --> DO
    CW --> AUTH
    AUTH --> PG
    AUTH --> D1
    AUTH --> R2
    AUTH --> VK
    PX -- "Direct UDP / WebSocket\n(ChaCha20-Poly1305)" --> Sessions
    AUTH -- "30s HMAC Slot Ticket" --> PX
```

### Multiplayer Session Flow

```mermaid
sequenceDiagram
    participant Player as PokoX Client
    participant Edge as Cloudflare Worker
    participant MM as Matchmaker
    participant CDN as R2 / Edge Cache
    participant Host as Game Session Slot

    Player->>Edge: Request join (gameId, wordVersion, token)
    Edge->>MM: Verify entitlement & allocate slot
    MM-->>Player: 30s signed HMAC ticket + slot endpoint
    Player->>CDN: Stream missing .pkx chunks (SHA-256 verified)
    Player->>Host: Encrypted handshake (sessionId, nonce, baseline)
    loop Every Simulation Tick
        Player->>Host: Bit-packed INPUT + delta frame
        Host-->>Player: Authoritative SNAP + projected-state hash
    end
```

### Publishing Pipeline

```mermaid
flowchart LR
    A["Build in Poko Studio\n(.mute + .ui.json + Assets)"] --> B["Local Preflight\n(Determinism Lint, .pkB, .pkx)"]
    B --> C["Developer Signature\n& Upload"]
    C --> D["Automated Gates\n(Recompile Match, Malware Scan,\n1,000-Tick Sandbox)"]
    D --> E{"Review Tier"}
    E -- "Tier 0\n(Clean & Default Caps)" --> F["Registry Signature"]
    E -- "Tier 1–3\n(Elevated Caps / Market)" --> G["Human Mod Review"]
    G --> F
    F --> H["Immutable Word Release\n(D1 Manifest + R2 Chunks)"]
```

### Mute Client/Server Determinism

```mermaid
flowchart TD
    SRC["Single .mute Source"] --> COMP["Mute Compiler\n(Determinism Lint + Capability Audit)"]
    COMP --> BC["Deterministic Bytecode\n+ .pkB State Schema"]
    BC --> CL["PokoX Client VM\n(Local Prediction & UI)"]
    BC --> SV["Server Authority VM\n(Validation & Tick Truth)"]
    CL -- "Projected-State Hash" --> GATE{"Authority Hash Gate"}
    SV -- "Authoritative Hash" --> GATE
    GATE -- "Match" --> OK["Tick Accepted"]
    GATE -- "Mismatch" --> CORR["Server Correction\n& Replay Log"]
```

### Pokoins Ledger Flow

```mermaid
flowchart LR
    MINT["system:mint"] -- "Weekly Grants\n& Task Rewards" --> PL["Players"]
    MINT -- "Activity-Proof\nPlay Payouts" --> DEV["Developers"]
    PL -- "Asset Purchases\n& Share Trades" --> SPLIT{"85% / 15% Split"}
    SPLIT -- "85%" --> DEV
    SPLIT -- "15% Tax" --> VOID["void / Tax Pool"]
    VOID -- "Pro-Rata\nDividends" --> SH["Game Shareholders"]
```

### Moderation & Appeals

```mermaid
flowchart LR
    R["Player Report or\nAutomated Detector"] --> O["Open Case"]
    O --> C["Claimed\n(Single-Use HMAC Key)"]
    C --> RV["Replay Viewer\n(.pkB + 64-Tick Ring)"]
    RV --> V["Dual-Vote Review\n(2 Distinct Moderators)"]
    V --> RES["Resolved\n(Reason Code Sent)"]
    RES -- "Within 30 Days" --> AP["Appealed\n(Fresh Moderator Pair)"]
    AP -- "Overturned" --> REV["Ledger & Status Reversal"]
```

---

## Building from Source

Requires **CMake 3.28+**, a **C++20** compiler, **Git**, and **Python 3.9+** (for tests). Dependency-enabled graphics builds also use **vcpkg** and **DiligentCore**.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON
cmake --build build --config Debug
ctest --test-dir build -C Debug --output-on-failure
```

See [docs/build.md](docs/build.md) for Windows (MSVC / NMake), Linux, and vcpkg setup details.

---

## Project Layout

| Directory | Contents |
|---|---|
| [`client/`](client/README.md) | PokoX player shells (Windows & Android) and session networking |
| [`studio/`](studio/README.md) | Poko Studio authoring shells and UI Maker tooling |
| [`mute/`](mute/README.md) | Mute lexer, parser, compiler, register VM, and standard library |
| [`engine/`](engine/README.md) | Core runtime: platform, RHI/rendering, fixed-point physics, audio, animation |
| [`server/`](server/README.md) | Session authority, matchmaker, identity, and UDP/WebSocket networking |
| [`backend/`](backend/README.md) | PostgreSQL/D1 schemas, edge workers, and storage adapters |
| [`assets/characters/`](assets/characters/Poko.md) | Poko character `.blend` source, textures, scripts, renders, and glTF export |
| [`docs/plan/`](docs/plan/README.md) | Architecture specifications, roadmap, and design documents |
| [`docs/build.md`](docs/build.md) | Build instructions, platform status, and CI configuration |

---

## Third-Party Libraries & Credits

Project Poko builds on the following open-source libraries and tools:

| Component | License | Role in Project Poko |
|---|---|---|
| [DiligentCore](https://github.com/DiligentGraphics/DiligentCore) | Apache-2.0 | Cross-platform graphics API abstraction (Vulkan, Direct3D 12, OpenGL) |
| [SDL3](https://github.com/libsdl-org/SDL) | zlib | Windowing, input events, and cross-platform OS abstraction |
| [Dear ImGui](https://github.com/ocornut/imgui) | MIT | Debug overlays, Mute debug console, and engine diagnostics UI |
| [egui / eframe](https://github.com/emilk/egui) | MIT / Apache-2.0 | Native Windows shell chrome (`poko_shell`) via Rust C ABI |
| [spdlog](https://github.com/gabime/spdlog) | MIT | Structured C++ logging |
| [Catch2](https://github.com/catchorg/Catch2) | BSL-1.0 | C++ unit testing framework |
| [musl / fdlibm](https://musl.libc.org/) | MIT | Deterministic binary64 `sin` and `cos` math kernels (`mute/third_party/musl_math`) |
| [Unicode 15.1 UCD](https://www.unicode.org/license.txt) | Unicode License | `XID_Start` / `XID_Continue` identifier tables for Mute |
| [Blender](https://www.blender.org/) | GPL | 3D modeling, rigging, animation, and render pipeline for Poko |

---

## License

Project Poko / PokoX is proprietary software; see [LICENSE](LICENSE) for full terms. Third-party dependencies listed above retain their respective open-source licenses.
