# 29 — AI Features, PokoBot Support & Semantic Discovery Spec

**Goal:** Add genuinely useful AI features (player/creator support assistant and semantic game discovery) without compromising security, fairness, or determinism.

*(Existing primitives: `server/ops/` (`pokox_ops_poko_bot_test`), `backend/storage/qdrant/`.)*

---

## 1. PokoBot Support & Creator Assistant (`poko_ops_poko_bot`)

- **Purpose:** Answer player troubleshooting questions (controls, connection/firewall, crash recovery) and creator Mute/Studio syntax questions on the Web Portal (`/support`) and Discord.
- **Strict Security & Isolation Rules:**
  - **Zero privileged access:** PokoBot runs with read-only access to public docs (`docs/`, `/docs`)—never has access to user JWTs, Postgres ledger rows, `TicketSigner` secrets, or moderation override APIs.
  - **Prompt-injection defense:** User input is strictly separated from system instructions; PokoBot cannot execute tools, issue refunds, or modify accounts.
  - **Escalation:** Unresolved account/billing/ban issues create a standard support ticket (`pokox_ops_support_tickets_test`) for human review.

## 2. Semantic Game Discovery (`backend/storage/qdrant/`, `DiscoveryRows`)

- **Vector indexing:** On game publish (`PUB-03` pass), embed game title, tags, and verified description into `qdrant/collections/games`.
- **Fair ranking:** Combine semantic relevance with real play metrics (active players, completion rate, low crash rate). **No hidden pay-to-win boost** without an explicit `"Sponsored"` label.
- **Safety filter:** Never surface `taken_down` or unverified games (`release_registry.resolve_live()` gate).
