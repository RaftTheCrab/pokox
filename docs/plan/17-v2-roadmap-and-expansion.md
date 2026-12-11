# 17 — Version 2.0 Roadmap & Long-Term Expansion

**Starts:** Only after **V1.0** is stable, live on Windows + Android + Web, and all `G1`–`G18` gates have held in production.  
**Scope:** Everything explicitly deferred from V1.0 (`old/01-roadmap-and-gates.md` "Explicitly deferred") plus scale-out features.

---

## 1. Engine & Graphics V2.0
- **Full GPU Rendering Pipeline:**
  - Replace fallback/forward paths with **virtualized geometry**, **hardware ray/path tracing** (optional high-end tier), **global illumination (GI)**, and **neural upscaling** (DLSS/FSR/XeSS) behind capability tiers (`G15` clean fallback to A-tier).
- **VR / XR Mode:**
  - Stereo rendering pass + spatialized `poko_shell` UI + 6-DoF controller mapping.
- **Audio DSP & Spatialization:**
  - Full 3D positional audio, occlusion, and Mute stdlib audio triggers.

## 2. Networking & Matchmaker Scale-Out
- **Multi-Region Matchmaker & Sharding:**
  - Distributed `SlotRegistry` across multiple regions (NA, EU, SEA) with latency-weighted allocation and >20-CCU room support (instanced shards).
- **Cross-Slot State Migration:**
  - Seamless player state migration between warm/draining slots without losing active session progress (explicitly cut from V1.0).
- **Zero-Downtime Hot-Patching:**
  - Rolling server upgrades with live connection handoff.

## 3. Economy & Marketplace V2.0
- **Order Book V2:**
  - Upgrade from V1.0 fixed/AMM-style atomic share trades (`G14`) to a full limit order book once real manipulation/liquidity data from V1.0 exists.
- **Creator Marketplace & Asset Store:**
  - Creators sell reusable `.pmes` models, `.mute` modules, and UI themes with automated revenue splits (`shares.cpp`).

## 4. Studio, Identity & Global Reach
- **Full SVG / HTML UI Import:**
  - Import rich vector/HTML layouts directly into `studio/shared/ui_document` (beyond V1.0's `.ui.json` subset).
- **Third-Party Identity Providers:**
  - Add Steam, Discord, Apple, and Google Sign-In alongside Firebase Auth.
- **Professional Localization at Scale:**
  - Expand beyond `en`/`zh`/`ar` to 15+ locales with automated pseudo-localization CI checks (`LOC-01`–`09`).

## 5. Cross-Play, Creator Payouts & AI-Assisted Moderation
- **Live Windows ↔ Android Cross-Play:**
  - Unified matchmaker sessions where Windows x64 and Android arm64 players share the same `pokox_host` arena with verified tick-hash parity (`G2`).
- **Creator Monetization & Payouts:**
  - Connect `shares.cpp` revenue splits (`pokox_studio_revenue_dashboard_test`) to compliant payout rails (e.g., Stripe Connect) with `Step-Up` KYC & tax/ledger audit trails.
- **AI-Assisted Moderation Triage:**
  - Pre-screen reported text/replay clips for obvious toxicity or bot patterns, always routing enforcement to the 2-human-moderator audit queue (`G13`, never silent auto-bans without audit).
