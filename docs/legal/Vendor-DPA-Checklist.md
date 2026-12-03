# Third-Party Services & Vendors (LEG-02)

**Last Updated:** `2026-12-03`  
**Version:** `1.0`

This document lists the third-party infrastructure services used by **PokoX** and the categories of data each service handles. Each service operates under its respective standard Terms of Service and privacy/data-processing terms.

---

## 1. Service Inventory

| Vendor | Role in PokoX | Data Involved | Owner |
|---|---|---|---|
| **Aiven** | PostgreSQL (ledger, identity, cases, audit), Valkey, Kafka, OpenSearch (catalog search) | Identity, email, phone, ledger, PII, catalog metadata | `Project Poko Ops` |
| **Cloudflare** | Workers, D1, R2, Durable Objects, Turnstile, edge cache | IP/edge logs, bot-check tokens, release manifests, slot registry, lobbies/chat, replay blobs | `Project Poko Ops` |
| **Google Firebase** | Auth, Firestore | Identity tokens, email/phone, live presence, reports | `Project Poko Ops` |
| **Hugging Face** | Platform backend/authority (single Space); no game sessions | Account, ledger, moderation, and publish data (session state in memory only) | `Project Poko Ops` |
| **Edgegap** | Game-session containers for platform-hosted sessions | Player IPs, session traffic, in-memory game state | `Project Poko Ops` |
| **GitHub** | Source mirror, releases | `.pk` source with contributor PII | `Project Poko Ops` |
| **Upstash** | Valkey-compatible cache | Ephemeral rate limits, presence, queue scores | `Project Poko Ops` |
| **Qdrant Cloud** | Vector search | Mute Library semantic index | `Project Poko Ops` |
| **Cloudinary** | Storefront image/video transforms | Public media | `Project Poko Ops` |
| **Sentry** | Opt-in release error telemetry | Error events, stack traces (no chat or tokens) | `Project Poko Ops` |
| **Axiom** | Observability, operational logs, and traces (`pokox-logs`) | Service logs, request traces (no passwords or auth tokens) | `Project Poko Ops` |
| **Layerbase** | Managed PostgreSQL | Identity, ledger, moderation cases, audit rows | `Project Poko Ops` |
| **Notion** | Internal project planning record | No end-user data | `Project Poko Ops` |
