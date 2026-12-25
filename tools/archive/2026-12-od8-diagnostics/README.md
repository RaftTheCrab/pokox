# OD-8 diagnostic scripts (archived 2026-12-18)

One-off PowerShell scripts used during OD-5..OD-8 staging bring-up and verification
(Hugging Face space deploys/diags, Cloudflare Hyperdrive probes, TLS fixes, OD-8 staging
proof, WSS probes, soak runs). Moved here from tools/deploy and tools/verify during the
OD-1 tree cleanup; kept deliberately as incident history, not maintained tooling.

Provenance: written ad hoc on the laptop during staging sessions, Nov-Dec 2026.
Nothing in CI or the build references them. Safe to delete once OD-6/OD-8 evidence
is superseded by the ops runbook.

Note: hf-logs.ps1 existed in two variants (tools/deploy and tools/verify); both preserved - the verify variant as hf-logs-verify-variant.ps1.
