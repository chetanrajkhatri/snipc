---
name: snipc
description: Shorten URLs, create custom aliases, manage link expiration and click limits, check click analytics, pause/resume or delete links, and export CSV reports using the SnipC REST API. Use whenever the user asks to shorten a URL, make a clean short link, check link clicks, or manage SnipC links.
---

# SnipC URL Shortener Skill

Use this skill to create and manage clean short URLs via a running **SnipC** server.

## Configuration

- **Default Base URL:** `https://snipc.onrender.com` (override with `SNIPC_URL` if running locally, e.g. `http://localhost:8080`).
- **Note on cold starts:** The free hosted instance on Render sleeps after inactivity; the first request may take up to ~50 seconds to wake up. Check `/api/health` if a request times out.

## Capabilities & Endpoints

All write endpoints accept `Content-Type: application/json` and return JSON.

### 1. Shorten a URL (`POST /api/shorten`)

Fields:
- `url` (required): Valid `http://` or `https://` destination URL (10–2048 chars).
- `slug` (optional): Custom alias (2–32 chars, `[a-zA-Z0-9_-]`, cannot be a reserved word: `api`, `static`, `health`, `favicon.ico`, `robots.txt`, `index.html`, `admin`, `new`, `shorten`, `links`, `export`). Omit for a random 6-char Base62 slug.
- `title` (optional): Short label/note (up to 128 chars).
- `tag` (optional): Category tag, e.g. `Docs`, `Work`, `Social` (up to 32 chars).
- `expires_days` (optional): Integer `1..3650` (auto-expires after N days).
- `max_clicks` (optional): Integer `>= 1` (use `1` for a one-time self-destruct link; `0` = unlimited).

```bash
curl -sS -X POST "${SNIPC_URL:-https://snipc.onrender.com}/api/shorten" \
  -H "Content-Type: application/json" \
  -d '{"url":"https://example.com/article","slug":"read","title":"Article","tag":"Docs","expires_days":30,"max_clicks":100}'
```

Response (`201 Created`):
```json
{
  "slug": "read",
  "short_url": "https://snipc.onrender.com/read",
  "target_url": "https://example.com/article",
  "title": "Article",
  "tag": "Docs",
  "status": "active",
  "clicks": 0,
  "max_clicks": 100,
  "paused": false,
  "created_at": "2027-01-02T06:00:00Z",
  "expires_at": "2027-02-01T06:00:00Z",
  "last_clicked_at": ""
}
```

### 2. List All Links & Click Stats (`GET /api/links`)

```bash
curl -sS "${SNIPC_URL:-https://snipc.onrender.com}/api/links"
```

### 3. Safe Link Preview (`GET /<slug>+`)

Append `+` to inspect destination, title, status, and click count without redirecting or incrementing clicks:
- `https://snipc.onrender.com/<slug>+`

### 4. Update / Pause / Resume a Link (`PATCH /api/links/<slug>`)

Updatable fields: `url`, `title`, `tag`, `expires_days` (`0` removes expiration), `max_clicks` (`0` = unlimited), `paused` (`true` or `false`).

```bash
curl -sS -X PATCH "${SNIPC_URL:-https://snipc.onrender.com}/api/links/read" \
  -H "Content-Type: application/json" \
  -d '{"paused":true}'
```

### 5. Delete a Link (`DELETE /api/links/<slug>`)

```bash
curl -sS -X DELETE "${SNIPC_URL:-https://snipc.onrender.com}/api/links/read"
```

### 6. Export Analytics as CSV (`GET /api/export`)

```bash
curl -sS -o snipc-links.csv "${SNIPC_URL:-https://snipc.onrender.com}/api/export"
```

### 7. Health Check (`GET /api/health`)

```bash
curl -sS "${SNIPC_URL:-https://snipc.onrender.com}/api/health"
```

## Error Handling & Agent Guidelines

- `400 Bad Request`: Invalid URL scheme (must be `http://` or `https://`) or invalid custom alias.
- `409 Conflict`: Custom alias is already taken — suggest a variation or omit `slug` for a random Base62 alias.
- `404 Not Found`: Slug does not exist.
- Redirect behavior on `GET /<slug>`: `302 Found` when `active`, `403 Forbidden` when `paused`, `410 Gone` when expired or click-capped.
- Always return the clickable `short_url` (and mention the `+` safe preview link when helpful) in your reply to the user.
