# PokoX Frontend (Website & Web Portal)

Official **PokoX** public website, download hub, `pokox://` game launcher, and authenticated Player / Creator / Moderator web portal.

See [`../docs/plan/16-website-and-web-portal.md`](../docs/plan/16-website-and-web-portal.md) for the full specification.

## Stack

- **Framework:** Next.js (App Router + TypeScript)
- **Deployment Target:** Cloudflare Workers with Static Assets (`@opennextjs/cloudflare`) or standalone Node
- **Styling:** Tailwind CSS v4 (CSS-first) mapping the `--poko-*` design tokens in `src/styles/tokens/pokox-dark.css`; theming rides the `data-theme` attribute on `<html>`. Tailwind's theme + utilities layers are imported first in the cascade; preflight is not enabled yet (it lands with the page-by-page migration). Per-feature CSS files (`sidebar-od2.css`, `header-search.css`, `avatar-editor.css`, `legal-accordion.css`) remain for surfaces that have not migrated.
- **Security:** Strict CSP, HSTS, `X-Frame-Options: DENY`, `nosniff`, zero client-side secrets

## Directory Overview

- `src/app/(public)/` — Landing (`/`), Game Catalog (`/games`; the `/games/[word]` detail route is being rebuilt as part of the OD-1 redesign), Downloads (`/download`), Live Status (`/status`), Docs & Legal (`/docs`, `/legal/[slug]`, `/terms`, `/privacy`, `/dmca`)
- `src/app/(portal)/app/` — Player (`/app`), Creator Studio (`/app/studio`), and Moderator Console (`/app/mod`)
- `src/app/api/` — BFF Route Handlers (`HttpOnly` cookie sessions, CSRF, `/api/health`, `/api/status`, `/api/games`, `/api/downloads/latest`)
- `src/components/` — `ui/` (shared primitives), `layout/`, `games/`, `downloads/`, `status/`, `portal/`, `docs/`
- `src/lib/` — `auth/`, `api/`, `launcher/` (`pokox://` protocol), `security/`, `legal/`, `i18n/`, `types/`
- `tests/` — `unit/`, `integration/` (e2e harness is not stood up yet)

## Local Development

```sh
npm install
npm run dev
```

## Checks

```sh
npm run typecheck   # tsc --noEmit
npm run lint        # eslint . (flat config; Next 16 removed `next lint`)
npm run test:unit   # vitest run
npm run build       # next build (Turbopack)
```
