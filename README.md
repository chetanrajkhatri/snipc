# SnipC — Clean URL Shortener in Pure C

> **Fast, clean URLs powered by pure C.**

SnipC is a self-contained URL shortener website built with **simple, portable C11** (zero external libraries or database servers) and a clean HTML/CSS/JS dashboard.

---

## Features

- **Clean URLs:** `http://localhost:8080/a7K9mP` redirects directly with `302 Found` (no `?id=` query strings).
- **Custom Aliases:** Create readable links like `http://localhost:8080/github`.
- **Click Analytics:** Counts every redirect and displays live totals in the web UI.
- **Persistent Storage:** Saves links atomically to `data/links.db` (tab-separated plain text).
- **REST API:** Accepts both JSON (`application/json`) and form-encoded (`application/x-www-form-urlencoded`) payloads.
- **Cross-Platform:** Compiles cleanly on Windows (Winsock2) and Linux/macOS (POSIX sockets).
- **Security-First C:** URL scheme validation (`http://`/`https://`), control-character rejection, allowlisted static files, JSON escaping, bounded buffers (`snprintf`), receive timeouts, and XSS-safe DOM rendering.

---

## Project Structure

```text
snipc/
├── src/
│   ├── main.c       # Socket setup, accept loop, CLI arguments
│   ├── http.h / .c  # HTTP/1.1 request parser & response builder
│   ├── router.h / .c# Clean URL routing, static allowlist, REST API
│   ├── store.h / .c # Dynamic array + atomic TSV file persistence
│   └── util.h / .c  # Base62 generator, validation, URL decode, JSON escape
├── public/
│   ├── index.html   # Clean web dashboard
│   ├── style.css    # Responsive light/dark UI styling
│   └── app.js       # Fetch API client & copy/filter/delete logic
├── data/
│   └── .gitkeep     # Persistent storage folder (creates links.db)
├── build.bat        # One-click Windows build (GCC / Clang / MSVC)
├── Makefile         # Linux / macOS / MinGW build file
└── README.md
```

---

## Clean URL & API Routes

| Method | Path | Description |
| :--- | :--- | :--- |
| `GET` | `/` | Web workspace (`Links`, `Analytics`, `API`) |
| `GET` | `/<slug>` | `302 Found` redirect (`403` if paused, `410` if expired/capped) |
| `POST` | `/api/shorten` | Create short URL (`url`, `slug`, `title`, `tag`, `expires_days`, `max_clicks`) |
| `GET` | `/api/links` | List all links with metadata, status, and click stats |
| `PATCH` / `PUT` | `/api/links/<slug>` | Update URL, title, tag, expiration, click limit, or pause state |
| `DELETE` | `/api/links/<slug>` | Delete a link |
| `GET` | `/api/export` | Download all links and analytics as CSV |
| `GET` | `/api/health` | Health check and link count |

---

## Build & Run

### Windows

1. If you don't have a C compiler yet, install MinGW-w64 GCC via winget:
   ```powershell
   winget install BrechtSanders.WinLibs.POSIX.UCRT
   ```
   (Restart your terminal afterwards so `gcc` is on `PATH`.)
2. Build and run:
   ```powershell
   .\build.bat
   .\snipc.exe 8080
   ```

### Linux / macOS

```bash
make
./snipc 8080
```

Then open **http://localhost:8080** in your browser.

---

## Quick API Test (`curl`)

```bash
# Shorten with custom alias
curl -X POST http://localhost:8080/api/shorten \
  -H "Content-Type: application/json" \
  -d '{"url":"https://www.kernel.org","slug":"linux"}'

# Inspect clean URL redirect
curl -i http://localhost:8080/linux

# List all links
curl http://localhost:8080/api/links

# Delete link
curl -X DELETE http://localhost:8080/api/links/linux
```

---

## Custom Port & Database File

```bash
./snipc 9000 data/my_links.db
```
