# SnipC

[![Build SnipC](https://github.com/chetanrajkhatri/link-shortener-snipc/actions/workflows/ci.yml/badge.svg)](https://github.com/chetanrajkhatri/link-shortener-snipc/actions/workflows/ci.yml)
![C11](https://img.shields.io/badge/language-C11-18181b?style=flat-square)
![Dependencies](https://img.shields.io/badge/dependencies-none-16a34a?style=flat-square)
![Platform](https://img.shields.io/badge/platform-Linux%20%7C%20macOS%20%7C%20Windows-52525b?style=flat-square)
[![License: MIT](https://img.shields.io/badge/license-MIT-blue?style=flat-square)](LICENSE)

**SnipC** is a self-hosted URL shortener built in **100% pure C11** with zero external dependencies and a server-side rendered web UI.

## Overview

- **Pure C11 Server & UI:** Server-rendered HTML/CSS dashboard (`src/ui.c`) with no JavaScript or third-party runtime dependencies.
- **Clean Redirects & Previews:** `GET /<slug>` issues a `302 Found` redirect; `GET /<slug>+` renders a safe destination preview before redirecting.
- **Link Lifecycle Controls:** Custom aliases, titles, tags, expiration dates, click limits (`410 Gone`), and pause/resume (`403 Forbidden`).
- **Atomic Persistence:** Crash-safe, human-readable tab-separated storage (`data/links.db`).
- **REST API & CSV Export:** Scriptable JSON endpoints and one-click analytics export.

## Quick Start

```bash
# Linux / macOS
git clone https://github.com/chetanrajkhatri/link-shortener-snipc.git
cd link-shortener-snipc
make && ./snipc 8080
```

```powershell
# Windows (MinGW-w64 / Clang / MSVC)
git clone https://github.com/chetanrajkhatri/link-shortener-snipc.git
cd link-shortener-snipc
.\build.bat
.\snipc.exe 8080
```

Run tests with `make test`, then open **http://localhost:8080**.

## Endpoints

| Method | Endpoint | Description |
| :--- | :--- | :--- |
| `GET` | `/` | Server-rendered SnipC dashboard |
| `GET` | `/<slug>` | `302 Found` redirect (`403` paused, `410` expired, `404` missing) |
| `GET` | `/<slug>+` | Safe link preview page |
| `POST` | `/api/shorten` | Create a link (`url`, `slug`, `title`, `tag`, `expires_days`, `max_clicks`) |
| `GET` | `/api/links` | List all links with click and status metadata |
| `PATCH` / `DELETE` | `/api/links/<slug>` | Update or delete a link |
| `GET` | `/api/export` | Export all links as CSV |
| `GET` | `/api/health` | Service health check |

## Architecture & Security

```text
src/       main.c, http.c, router.c, ui.c, store.c, util.c
tests/     test_snipc.c (C11 unit test suite)
data/      runtime links.db storage
```

Compiled with `-std=c11 -Wall -Wextra -Wpedantic -O2`. Enforces `http://`/`https://` URL allowlisting, strict `Content-Length` bounds, HTML/JSON/CSV escaping, and `SO_RCVTIMEO` socket timeouts.
