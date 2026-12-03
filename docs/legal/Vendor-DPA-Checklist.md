# Third-Party Services & Vendors DPA Checklist (LEG-02)

**Last Updated:** `2026-12-03`  
**Version:** `1.0`  
**Owner:** `Project Poko Ops` (`privacy@pokox.dpdns.org`)

This document tracks the third-party infrastructure sub-processors used by **PokoX**, the data each handles, their Data Processing Agreement (**DPA**) status, and applicable cross-border transfer mechanisms (**EU SCCs**, **UK IDTA**, **EU-US Data Privacy Framework (DPF)**, **PH R.A. 10173**, **Brazil LGPD**, and **PIPL** where applicable).

---

## 1. Service & DPA Inventory

| Vendor | Role in PokoX | Data Involved | Primary Region | Transfer Mechanism | DPA Status | Owner |
|---|---|---|---|---|---|---|
| **Aiven** | PostgreSQL (ledger, identity, cases, audit), Valkey, Kafka, OpenSearch (catalog search) | Identity, email, phone, ledger, PII, catalog metadata | EU / US / APAC (configurable) | Standard DPA + EU SCCs / UK IDTA | `Standard Online DPA — Needs Counsel Verification` | `Project Poko Ops` |
| **Cloudflare** | Workers, D1, R2, Durable Objects, Turnstile, edge cache | IP/edge logs, bot-check tokens, release manifests, slot registry, lobbies/chat, replay blobs | Global Edge / US / EU | Cloudflare DPA + EU SCCs / UK IDTA / DPF | `Standard Online DPA — Needs Counsel Verification` | `Project Poko Ops` |
| **Google Firebase** | Auth, Firestore | Identity tokens, email/phone, live presence, reports | US / Global | Google Cloud Data Processing Addendum + SCCs / DPF | `Standard Online DPA — Needs Counsel Verification` | `Project Poko Ops` |
| **Hugging Face** | Platform backend/authority (single Space); no game sessions | Account, ledger, moderation, and publish data (session state in memory only) | US / EU | HF Terms / DPA (verify enterprise/zero-retention terms) | `Pending Review` | `Project Poko Ops` |
| **Edgegap** | Game-session containers for platform-hosted sessions | Player IPs, session traffic, in-memory game state | Global Edge | Edgegap DPA / SCCs | `Pending Review` | `Project Poko Ops` |
| **GitHub** | Source mirror, releases | `.pk` source with contributor PII (opt-in public mirrors) | US / Global | GitHub DPA + SCCs / DPF | `Standard Online DPA — Needs Counsel Verification` | `Project Poko Ops` |
| **Upstash** | Valkey-compatible cache | Ephemeral rate limits, presence, queue scores | US / EU | Upstash DPA + SCCs | `Standard Online DPA — Needs Counsel Verification` | `Project Poko Ops` |
| **Qdrant Cloud** | Vector search | Mute Library semantic index | US / EU | Qdrant Cloud DPA + SCCs | `Pending Review` | `Project Poko Ops` |
| **Cloudinary** | Storefront image/video transforms | Public media | US / EU | Cloudinary DPA + SCCs / DPF | `Standard Online DPA — Needs Counsel Verification` | `Project Poko Ops` |
| **Sentry** | Opt-in release error telemetry | Error events, stack traces (no chat or tokens) | US / EU | Sentry DPA + SCCs / DPF | `Standard Online DPA — Needs Counsel Verification` | `Project Poko Ops` |
| **Axiom** | Observability, operational logs, and traces (`pokox-logs`) | Service logs, request traces (no passwords or auth tokens) | US / EU | Axiom DPA + SCCs | `Pending Review` | `Project Poko Ops` |
| **Layerbase** | Managed PostgreSQL | Identity, ledger, moderation cases, audit rows | Configurable | Layerbase DPA / SCCs | `Pending Review` | `Project Poko Ops` |
| **Notion** | Internal project planning record | No end-user data | US | N/A (Internal Only — No End-User PII) | `No End-User PII` | `Project Poko Ops` |

---

## 2. Pre-Launch Verification Rules (`LEG-02`)
1. Every vendor processing end-user PII must have a signed or accepted DPA prior to production launch.
2. For **PRC (PIPL)** users, ensure region-pinning or separate cross-border transfer consent and impact assessments are completed before enabling PRC traffic.
3. Review this inventory whenever a sub-processor is added, replaced, or changes data-residency regions.
