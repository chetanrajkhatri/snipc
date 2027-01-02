# SnipC

[![Build SnipC](https://github.com/chetanrajkhatri/snipc/actions/workflows/ci.yml/badge.svg)](https://github.com/chetanrajkhatri/snipc/actions/workflows/ci.yml)
![C11](https://img.shields.io/badge/language-C11-18181b?style=flat-square)
![Dependencies](https://img.shields.io/badge/dependencies-none-16a34a?style=flat-square)
![Platform](https://img.shields.io/badge/platform-Linux%20%7C%20macOS%20%7C%20Windows-52525b?style=flat-square)
[![License: MIT](https://img.shields.io/badge/license-MIT-blue?style=flat-square)](LICENSE)

**SnipC** is a minimal, self-hosted link management platform with clean short URLs, dynamic QR codes (link ↔ QR), safe link previews (`/slug+`), click analytics, expiration controls, and a clean light/dark web workspace.

---

## Features

- **Clean Short URLs:** `http://localhost:8080/a7K9mP` redirects via `302 Found` (no `?id=` query strings).
- **Custom Aliases:** Create readable slugs like `http://localhost:8080/docs` with collision & reserved-word checks.
- **Expiration & Click Caps:** Auto-expire links by date (`24h`, `7d`, `30d`, `90d`) or max clicks, serving a clean `410 Gone` page.
- **Dynamic Editing & Pause/Resume:** Update destination URL, title, tag, expiration, or click limit without changing the short URL; pause links anytime (`403` status page).
- **Offline QR Codes:** Built-in client-side SVG QR encoder (zero external APIs) with color presets and **SVG / PNG download**.
- **UTM Campaign Builder:** Append `utm_source`, `utm_medium`, and `utm_campaign` right from the creator drawer.
- **Analytics & CSV Export:** Live click counts, top links chart, tag breakdown, status summary, and one-click `GET /api/export` CSV download.
- **Bulk Management:** Multi-select pause, resume, delete, live search (`Ctrl+K`), tag & status filters, and sorting.
- **Persistent Storage:** Atomic tab-separated storage (`data/links.db`) — human-readable and crash-safe (no SQLite required).
- **Cross-Platform C11:** Compiles cleanly with `-std=c11 -Wall -Wextra -Wpedantic -O2` on **Linux, macOS, and Windows (Winsock2)**.

---

## Quick Start

### GitHub Codespaces / Linux / macOS

```bash
git clone https://github.com/chetanrajkhatri/snipc.git
cd snipc
make
./snipc 8080
```

### Windows (MinGW-w64 / Clang / MSVC)

```powershell
git clone https://github.com/chetanrajkhatri/snipc.git
cd snipc
.\build.bat
.\snipc.exe 8080
```

Open **http://localhost:8080** in your browser.  
Custom port and database path: `./snipc 9000 data/custom.db`

---

## Clean URL & REST API

| Method | Endpoint | Description |
| :--- | :--- | :--- |
| `GET` | `/` | Web workspace (`Links`, `Analytics`, `API`) |
| `GET` | `/<slug>` | `302 Found` redirect (`403` paused, `410` expired/capped, `404` missing) |
| `GET` | `/<slug>+` | Safe link preview page showing destination URL and metadata before redirecting |
| `POST` | `/api/shorten` | Create a link (`url`, `slug`, `title`, `tag`, `expires_days`, `max_clicks`) |
| `GET` | `/api/links` | List all links with status and click metadata |
| `PATCH` / `PUT` | `/api/links/<slug>` | Update destination, title, tag, expiration, click limit, or pause state |
| `DELETE` | `/api/links/<slug>` | Delete a link |
| `GET` | `/api/export` | Export all links and analytics as CSV |
| `GET` | `/api/health` | Health check and total link count |

### Example (`curl`)

```bash
# Create a link with custom alias, tag, expiration & click limit
curl -X POST http://localhost:8080/api/shorten \
  -H "Content-Type: application/json" \
  -d '{"url":"https://www.kernel.org","slug":"linux","title":"Linux Kernel","tag":"Docs","expires_days":30,"max_clicks":500}'

# Follow redirect header
curl -i http://localhost:8080/linux

# Pause a link
curl -X PATCH http://localhost:8080/api/links/linux \
  -H "Content-Type: application/json" \
  -d '{"paused":true}'

# Export analytics as CSV
curl -O http://localhost:8080/api/export
```

---

## Project Architecture

```text
snipc/
├── src/
│   ├── main.c         # Socket listener (Winsock2 / POSIX), timeouts, CLI flags
│   ├── http.h / .c    # Bounded HTTP/1.1 parser & response builders
│   ├── router.h / .c  # Clean URL routing, allowlisted static files, REST API
│   ├── store.h / .c   # Dynamic array + atomic TSV persistence (data/links.db)
│   └── util.h / .c    # Base62 slugs, validation, JSON/CSV escaping, UTC time
├── public/
│   ├── index.html     # Clean light/dark link workspace
│   ├── style.css      # Minimal neutral design system
│   └── app.js         # API client, bulk actions, analytics, offline QR generator
├── data/
│   └── .gitkeep       # Runtime storage directory (creates links.db automatically)
├── .github/workflows/
│   └── ci.yml         # Automated GCC (Linux) & MinGW-w64 (Windows) builds
├── Makefile
├── build.bat
└── LICENSE
```

---

## Security Design

- **URL scheme allowlist:** Only `http://` and `https://` accepted (blocks `javascript:`, `data:`, `file:`).
- **Header & delimiter injection protection:** Rejects ASCII control characters in URLs and sanitizes text fields stored in `data/links.db`.
- **Path traversal prevention:** Static files served through an explicit allowlist (`index.html`, `style.css`, `app.js`).
- **Bounded memory & timeouts:** Strict `Content-Length` overflow guards, `snprintf` everywhere, and `SO_RCVTIMEO` socket timeouts.
- **XSS protection:** Safe DOM creation (`textContent`) on the frontend and proper JSON/CSV escaping on the backend.

---

## License

Licensed under the [MIT License](LICENSE).
