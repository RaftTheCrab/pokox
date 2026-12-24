# 31 — Disaster Recovery, Multi-Region Failover & 1,000+ CCU Scale Blueprint

**Goal:** Define exact recovery objectives, capacity math, and game-day drills so PokoX survives hardware failure, region outages, and viral traffic spikes.

---

## 1. Recovery Objectives (RPO / RTO)

| Component | RPO (Max Data Loss) | RTO (Max Downtime) | Mechanism |
|---|---|---|---|
| **Economy & Identity DB (Postgres)** | `<= 5 minutes` | `<= 15 minutes` | Continuous WAL archiving to R2 + automated standby promotion |
| **Object Assets & Releases (R2/CDN)** | `0` (multi-region) | `< 1 minute` | Content-addressed R2 + GitHub Releases mirror (`PUB-09`) |
| **Rate Limits & Queue Cache (Valkey)** | Ephemeral | `< 30 seconds` | Auto-rebuild from Postgres + slot heartbeats |
| **Game Servers (`pokox_host`)** | Active match state (`<= 30 s` window) | `< 10 seconds` | `jobs/wake` spins replacement Edgegap/K8s pod; players rejoin queue cleanly |

## 2. Scaling Math (20-CCU Cap Per Slot)

- **1 `pokox_host` slot:** `20` CCU (`Matchmaker::kSlotCap = 20`, `G11`).
- **1 `pokox_host` process:** up to `3` slots = `60` CCU (`~6–30 MB` RSS, single-core 30 Hz tick `< 5 ms`).
- **1,200 CCU:** `20` `pokox_host` pods across `NA`, `EU`, `SEA` behind Edgegap/K8s HPA (autoscale trigger at `70%` ready-slot utilization).
- **10,000+ CCU (V2.0):** Regional sharded `SlotRegistry` (`V2-01`) + warm-pool buffer (`20%` spare `Ready` slots pre-warmed before peak hours).

## 3. Quarterly Game-Day Chaos Drills (`backend/tests/chaos/`)

1. **Primary DB Failover:** Kill primary Postgres in staging -> verify standby promotion in `< 15 min` and `SUM(ledger_rows.delta) == 0` (`G10`).
2. **Region Outage:** Blackhole `NA-East` game servers -> verify `workers/match` routes new `JOIN`s to `NA-West` / `EU` and `/status` updates automatically.
3. **Traffic Spike (10x):** Replay `10x` login + `allocate` burst -> verify `workers/ratelimit` protects Postgres (`0` OOMs) while `jobs/wake` scales warm slots.
