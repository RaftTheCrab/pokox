# PokoX Frontend (Website & Web Portal)

Official **PokoX** public website, download hub, `pokox://` game launcher, and authenticated Player / Creator / Moderator web portal.

See [`../docs/plan/16-website-and-web-portal.md`](../docs/plan/16-website-and-web-portal.md) for the full specification.

## Stack

- **Framework:** Next.js (App Router + TypeScript)
- **Deployment Target:** Cloudflare Workers with Static Assets (`@opennextjs/cloudflare`) or standalone Node
- **Visual System:** Classic 2008 desktop bevel & gloss tokens matching `client/windows/bridge/poko-shell`
- **Security:** Strict CSP, HSTS, `X-Frame-Options: DENY`, `nosniff`, zero client-side secrets

## Directory Overview

- `src/app/(public)/` — Landing (`/`), Game Catalog & `pokox://` Launcher (`/games/[word]`), Downloads (`/download`), Live Status (`/status`), Docs & Legal (`/docs`, `/legal/[slug]`, `/terms`, `/privacy`, `/dmca`)
- `src/app/(portal)/app/` — Player (`/app`), Creator Studio (`/app/studio`), and Moderator Console (`/app/mod`)
- `src/app/api/` — BFF Route Handlers (`HttpOnly` cookie sessions, CSRF, `/api/health`, `/api/status`, `/api/games`, `/api/downloads/latest`)
- `src/components/` — `ui/` (2008 bevel/gloss primitives), `layout/`, `games/`, `downloads/`, `status/`, `portal/`, `docs/`
- `src/lib/` — `auth/`, `api/`, `launcher/` (`pokox://` protocol), `security/`, `legal/`, `i18n/`, `types/`
- `tests/` — `unit/`, `integration/`, `e2e/`, `security/`

## Local Development

```sh
npm install
npm run dev
```
