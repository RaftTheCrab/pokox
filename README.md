# Project Poko (PokoX — pronounced *Poko-Ex*)

![PokoX](PokoX.jpg)

**Project Poko** (**PokoX**, read as **"Poko-Ex"**) is a free, non-profit 3D game platform and creation kit for Windows and Android. Players use **PokoX** to launch and play games, creators use **Poko Studio** to build and publish them, moderators use **Poko Mod** to review reports and replays, and everything runs on **Mute**—a deterministic scripting language where client prediction and server authority share the same code.

## Why This Exists

Project Poko started around **June 8, 2026** from a simple moment while playing a game with a friend: *"What if I made a sandboxed game platform similar to games like Roblox, but completely free?"*

The first attempt failed miserably—the scope was huge, the architecture wasn't ready, and things broke faster than they could be built. After stepping back and rethinking the design over the next few months, the pieces finally clicked: a clean C++20 runtime, a deterministic scripting language (**Mute**), declarative `.pkB` authority validation, and native Windows/Android shells came together into a working system.

- **Non-Profit & Not For Sale**: Project Poko is a non-profit initiative and is not for sale.
- **Free for Players**: There are no paid tiers, no cash-ins, and nothing sold by PokoX for real money.
- **Developer-Funded / Community Hosting**: The platform itself does not sell hosting or charge players. Beyond free-tier and donated community nodes, **developers** are the ones who spend on or bring their own servers (BYOS) for their games.

## Contents

- [Platform Rules, Legal & Pokoins Policy](#platform-rules-legal--pokoins-policy)
- [Applications](#applications) — [PokoX](#pokox) · [Poko Studio](#poko-studio) · [Poko Mod](#poko-mod)
- [Mute](#mute)
- [Player Features](#player-features)
- [Developer Features](#developer-features)
- [How It Works](#how-it-works)
- [Supported Platforms & Requirements](#supported-platforms--requirements)
- [Project Status & Roadmap](#project-status--roadmap)
- [Building from Source](#building-from-source)
- [Project Layout](#project-layout)
- [How to Contribute](#how-to-contribute)
- [FAQ](FAQ.md)
- [Credits & Acknowledgements](#credits--acknowledgements)
- [Third-Party Libraries & Credits](#third-party-libraries--credits)
- [License](#license)
- [Contact](#contact)

| Application | Who it's for | Platforms | What it does |
|---|---|---|---|
| **PokoX** | Players | Windows, Android | Game launcher, `.pkx` chunk streaming, offline play, multiplayer client |
| **Poko Studio** | Creators | Windows, Android | 3D scene & game editor, Mute IDE/debugger, Visual UI Maker, `.pkx` asset packager, publishing preflight |
| **Poko Mod** | Moderators | Windows | Live server/session browser, `.pkB` replay viewer, dual-vote case management |

---

## Platform Rules, Legal & Pokoins Policy

![Pokoin](Pokoin.png)

> **v1.0 Policy Notice:** The legal documents under [`docs/legal/`](docs/legal/README.md) (version `1.0`, effective `2026-12-03`) are primarily governed by the laws of the **Republic of the Philippines** while incorporating regional protections for the **EU/EEA, UK, United States, Brazil, Canada, Australia, Japan, South Korea, ASEAN, and PRC**. For v1, online accounts are **13+ only** (under-13 users may use offline Guest Mode only) and the **Exchange** is disabled. See [`docs/plan/20-legal-privacy.md`](docs/plan/20-legal-privacy.md) for the compliance checklist and data-retention map.

- **Pokoins are not real money**: Pokoins have **zero cash value**. They **cannot be bought, sold, or traded for real currency**, and they are **non-transferable outside PokoX**.
- **Developer external sales (allowed) vs. player RMT (prohibited)**: Creators may sell their own copyright-owned games, access keys, or standalone assets **externally** outside PokoX (with PokoX taking 0% and never touching payments), provided they accept sole responsibility for taxes/refunds, disclose that PokoX is not the seller, and do not tie sales to Pokoins. **Player-to-player real-money trading (RMT)**—such as players selling in-game pets, items, or accounts for cash—is strictly prohibited, and developers are required to include these terms.
- **No secondary market or cash-out**: There is no peer-to-peer real-money trading, no cash-out, and no real-money consideration between users. Game shares are virtual support units only, not financial securities or investments.
- **No farming or bypassing**: Automating accounts for grants or payouts, tampering with authority validation, or bypassing publishing gates and moderation rules is prohibited.
- **Privacy by design**: Refresh tokens stay in the OS keystore (Windows Credential Manager / Android Keystore), telemetry is minimal and opt-in with zero ad tracking, and replay rings exclude inventory and economy fields.
- **Age, safety & non-involvement**: PokoX is a **general-audience platform and is not prioritized for children**. Online play requires an account aged 13+ (guest mode is offline single-player only with zero telemetry; 13–17 accounts have restricted chat and no Exchange access). Because games are created by independent third parties, PokoX **cannot guarantee a "safe space"** and **does not get involved** in private player or developer disputes beyond enforcing Platform rules.
- **Copyright, DMCA & developer accountability**: Creators retain copyright in their games and assets, granting PokoX a license to host and distribute them. Project Poko is a neutral intermediary and **is not held accountable** for infringing or copied games—the **uploading developer is solely liable**, and infringing applications are **forcefully and immediately removed** under our [Copyright & Takedown Policy](docs/legal/DMCA-Policy.md).

### Legal & Governance Documents

| Document | Scope |
|---|---|
| [Terms of Service](docs/legal/ToS.md) | Eligibility, non-monetary service terms, user obligations, and enforcement |
| [Virtual Currency & Refund Terms](docs/legal/Virtual-Currency-and-Refund-Terms.md) | Pokoins rules, ledger authority, activity proof, holds, and reversal policy |
| [Marketplace & Exchange Terms](docs/legal/Marketplace-and-Exchange-Terms.md) | Asset sales, game shares, 85%/15% tax-pool split, and 18+ Exchange rules |
| [Developer Agreement](docs/legal/Developer-Agreement.md) | Publishing rights, `.pkx`/`.pkB` obligations, BYO server terms, and payouts |
| [End User License Agreement (EULA)](docs/legal/EULA.md) | Client software license and usage restrictions |
| [Community Guidelines](docs/legal/Community-Guidelines.md) | Acceptable behavior, content rules, and safety standards |
| [Privacy Policy](docs/legal/Privacy-Policy.md) | Data collection, GDPR/CCPA/PIPL rights, and retention |
| [Children's Privacy Notice](docs/legal/Childrens-Privacy-Notice.md) | COPPA parental consent, age gates, and restricted account tiers |
| [Data Map](docs/legal/Data-Map.md) | Where user, ledger, replay, and audit data live and how long each is kept |
| [DMCA Policy](docs/legal/DMCA-Policy.md) | Copyright takedown, counter-notice, and repeat-infringer process |
| [Moderator Code of Conduct](docs/legal/Moderator-Code-of-Conduct.md) | Hash-key usage, dual-vote neutrality, privacy, and appeal handling |
| [Vendor DPA Checklist](docs/legal/Vendor-DPA-Checklist.md) | Third-party infrastructure processor agreements |
| [Incident Response Runbook](docs/legal/Incident-Response-Runbook.md) | Security & data-breach response procedure (72-hour GDPR clock) |
| [Data Protection Impact Assessment (DPIA)](docs/legal/DPIA.md) | Privacy risk assessment and architectural mitigations |
| [Donor Agreement](docs/legal/Donor-Agreement.md) | 18-clause terms for community-donated compute nodes |
| [Contributor CLA & DCO](docs/legal/Contributor-CLA.md) | Contributor license grant, DCO sign-off, and governance boundaries |
| [Transparency Report Template](docs/legal/Transparency-Report-Template.md) | Periodic public reporting for takedowns, moderation, DSRs, and breaches |
| [Legal Suite Index (`LEG-01`–`LEG-07`)](docs/legal/README.md) | Full legal document index and pre-launch compliance gate tracker |
| [Third-Party Notices](THIRD-PARTY-NOTICES) | Bundled open-source library and font license notices |
| [Security Policy](SECURITY.md) | Vulnerability reporting and disclosure |
| [Code of Conduct](CODE_OF_CONDUCT.md) & [Contributing](CONTRIBUTING.md) | Contributor standards and project participation |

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

- **3D Scene & Game Editor**: Assemble 3D worlds, configure entities and physics, and test gameplay deterministically inside the Studio viewport.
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
- **Pokoins (Virtual Economy)**: A reputation-only currency backed by a double-entry ledger—no real money enters or leaves the platform. Players earn weekly grants, creators earn play payouts verified by activity-proof challenges, and (when the Exchange is enabled in a future release) games can issue shares that pay pro-rata dividends from a 15% marketplace tax pool.
- **Localization & Accessibility**: Interactive UI widgets expose accessibility nodes automatically, with full CLDR plural rules, right-to-left (RTL) layout flipping, and SDF font fallback chains.

---

## Developer Features

> **Developer Notice — Review Wait Times**: Project Poko / PokoX is run by a very small team and community. While clean updates with default capabilities can pass automated Tier 0 checks, uploading a new game or triggering manual review (Tier 1–3) **may take several days or even weeks** before approval. Please plan your release schedule accordingly.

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
    PX -- "Direct UDP / WebSocket\n(ChaCha20-Poly1305)" --> EG
    PX --> BYO
    PX --> DN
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
    REPORT["Player Report or<br/>Automated Detector"] --> OPEN["Open Case"]
    OPEN --> CLAIMED["Claimed<br/>(Single-Use HMAC Key)"]
    CLAIMED --> REPLAY["Replay Viewer<br/>(.pkB + 64-Tick Ring)"]
    REPLAY --> VOTE["Dual-Vote Review<br/>(2 Distinct Moderators)"]
    VOTE --> RESOLVED["Resolved<br/>(Reason Code Sent)"]
    RESOLVED -- "Within 30 Days" --> APPEALED["Appealed<br/>(Fresh Moderator Pair)"]
    APPEALED -- "Overturned" --> REVERSED["Ledger & Status Reversal"]
```

---

## Supported Platforms & Requirements

| Target | Status / Minimum OS | Graphics Backends (Target) | Notes |
|---|---|---|---|
| **Windows** | Windows 11+ (x64) | Direct3D 12 (preferred), Vulkan, OpenGL 4.6 fallback | PokoX, Poko Studio, and Poko Mod |
| **Android** | Android 11+ (ARM64) | Vulkan (preferred), OpenGL ES 3.2 fallback | PokoX and Poko Studio |
| **Linux** | **Coming Soon** *(Late 2027, if project succeeds)* | Vulkan / OpenGL | Currently used for development & CI tests; desktop release planned for Late 2027 |
| **macOS** | **Coming Soon** *(Late 2027, if project succeeds)* | Metal / Vulkan (MoltenVK) | Planned for Late 2027 if the project succeeds |

### Player & Creator Requirements
- **Architecture:** 64-bit x86_64 (Windows) or ARM64 (Android)
- **Memory (RAM):** 4 GB minimum (8 GB+ recommended for Poko Studio)
- **Graphics:** GPU supporting Direct3D 12, Vulkan 1.1+, or OpenGL 4.6 (Windows); Vulkan 1.1+ or OpenGL ES 3.2 (Android)
- **Storage:** ~500 MB for the client, plus up to **8 GB** for the local LRU `.pkx` chunk cache (cached single-player games run offline)
- **Network:** Internet connection for sign-in, multiplayer, and game downloads (offline play works for already-cached single-player games)
- **Account:** Free account (13+ for online play; under-13 supported via offline Guest Mode)

### Building from Source
- CMake 3.28+, a C++20 compiler (MSVC on Windows, GCC/Clang on Linux), Git, Python 3.9+ (for tests), Rust (for the Windows `egui` shell), and `vcpkg` + DiligentCore for graphics-enabled builds.

---

## Project Status & Roadmap

Project Poko is actively in development—the core engine, language, and server foundations are working and tested, while the end-user applications are still being assembled:

- **Working today**:
  - Cross-platform C++20 engine foundation, SDL3 windowing, and Diligent/Vulkan clear-color rendering
  - Deterministic fixed-point physics (broadphase, GJK/EPA, sequential-impulse solver, character controller) and visual `f32` solver
  - **Mute** lexer, parser, compiler, register VM, deterministic math (`musl`/`fdlibm`), standard library, and local build tool
  - Server stack: identity & device TOFU binding, UDP/WebSocket networking with ChaCha20-Poly1305 & XOR-FEC, `.pkB` schema authority, replay ring, and matchmaker
  - **Poko** character source (`assets/characters/Poko.blend`), textures, animations, and glTF export
- **In progress**:
  - Full **PokoX** launcher, **Poko Studio** UI Maker / scene editor, and **Poko Mod** UI integration
  - `.pkx` asset importer and Android APK packaging
  - Formal legal counsel review of all drafts in [`docs/legal/`](docs/legal/) before public launch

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

## How to Contribute

Contributors are welcome—anyone who submits a bug fix, pull request, or improvement is recognized as a participating member of the project community under [LICENSE](LICENSE).

- **Code & Bug Fixes**: Fork on GitHub solely to open a pull request, follow [CONTRIBUTING.md](CONTRIBUTING.md) and [CODE_OF_CONDUCT.md](CODE_OF_CONDUCT.md), and run the local CTest suite before submitting.
- **Translations & Accessibility**: Help review or refine localized strings and RTL layouts.
- **Community Server Nodes**: Once hosting opens up, community members can donate server capacity to run game sessions (donated nodes are isolated and never access account, ledger, or moderation data).
- **Security Issues**: Please report vulnerabilities privately per [SECURITY.md](SECURITY.md) or via **security@pokox.dpdns.org**.

---

## Credits & Acknowledgements

- **Founding & Planning**: **Raft-The-Crab** — Founder, project planner, and lead vision.
- **Domain & Infrastructure**: Special thanks to **[DigitalPlat](https://domain.digitalplat.org/)** (FreeDomain) for providing the free `dpdns.org` public suffix subdomain (`pokox.dpdns.org`) used by Project Poko.
- **AI Acknowledgements**: Special thanks to **Claude** (including Opus 5.5, Fable 5), **Gemini** (including Gemini 4 Hydrogen), **ChatGPT** (including GPT 6.1 SOL), and **HY4** (Chinese AI model) for assistance across architecture planning, specifications, code, and documentation.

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

Project Poko / PokoX is **source-available proprietary software**—made publicly viewable for **transparency**, not for copying or redistribution. Because this is a non-profit, \$0-budget project, we cannot pay for commercial Windows 11 code-signing certificates or paid Android store/signing infrastructure; publishing the source lets anyone inspect how the applications work and verify builds locally. See [LICENSE](LICENSE) for full terms. Third-party dependencies listed above retain their respective open-source licenses.

---

## Contact

- **General Support & Appeals:** `support@pokox.dpdns.org`
- **Legal & Licensing:** `legal@pokox.dpdns.org`
- **Privacy & Data Requests:** `privacy@pokox.dpdns.org`
- **Security Vulnerabilities:** `security@pokox.dpdns.org`
- **Copyright & Takedowns:** `dmca@pokox.dpdns.org`

See also [FAQ.md](FAQ.md) for common questions.
