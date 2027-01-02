#include "ui.h"
#include "util.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    char *data;
    size_t len;
    size_t cap;
    int oom;
} StrBuf;

static void sb_init(StrBuf *sb) {
    sb->cap = 8192;
    sb->len = 0;
    sb->oom = 0;
    sb->data = malloc(sb->cap);
    if (!sb->data) {
        sb->oom = 1;
        sb->cap = 0;
    } else {
        sb->data[0] = '\0';
    }
}

static void sb_free(StrBuf *sb) {
    free(sb->data);
    sb->data = NULL;
    sb->len = 0;
    sb->cap = 0;
}

static int sb_reserve(StrBuf *sb, size_t extra) {
    if (sb->oom) return -1;
    if (sb->len + extra + 1 <= sb->cap) return 0;
    size_t new_cap = sb->cap * 2;
    while (new_cap < sb->len + extra + 1) {
        new_cap *= 2;
    }
    char *grown = realloc(sb->data, new_cap);
    if (!grown) {
        sb->oom = 1;
        return -1;
    }
    sb->data = grown;
    sb->cap = new_cap;
    return 0;
}

static void sb_append_n(StrBuf *sb, const char *s, size_t n) {
    if (!s || n == 0 || sb_reserve(sb, n) != 0) return;
    memcpy(sb->data + sb->len, s, n);
    sb->len += n;
    sb->data[sb->len] = '\0';
}

static void sb_append(StrBuf *sb, const char *s) {
    if (!s) return;
    sb_append_n(sb, s, strlen(s));
}

static void sb_appendf(StrBuf *sb, const char *fmt, ...) {
    if (sb->oom) return;
    va_list args;
    va_start(args, fmt);
    va_list copy;
    va_copy(copy, args);
    int needed = vsnprintf(NULL, 0, fmt, copy);
    va_end(copy);
    if (needed < 0 || sb_reserve(sb, (size_t)needed) != 0) {
        va_end(args);
        return;
    }
    vsnprintf(sb->data + sb->len, sb->cap - sb->len, fmt, args);
    sb->len += (size_t)needed;
    va_end(args);
}

static void sb_append_html(StrBuf *sb, const char *src) {
    if (!src) return;
    for (size_t i = 0; src[i] != '\0'; i++) {
        switch (src[i]) {
            case '&':  sb_append_n(sb, "&amp;", 5); break;
            case '<':  sb_append_n(sb, "&lt;", 4); break;
            case '>':  sb_append_n(sb, "&gt;", 4); break;
            case '"':  sb_append_n(sb, "&quot;", 6); break;
            case '\'': sb_append_n(sb, "&#39;", 5); break;
            default:   sb_append_n(sb, &src[i], 1); break;
        }
    }
}

static const char *COMMON_CSS =
    "<style>"
    ":root{color-scheme:light dark;--bg:#f6f7f9;--card:#fff;--fg:#111827;"
    "--muted:#6b7280;--border:#e5e7eb;--accent:#2563eb;--accent-fg:#fff;"
    "--danger:#dc2626;--ok:#16a34a;--warn:#d97706}"
    "@media(prefers-color-scheme:dark){:root{--bg:#0b0f17;--card:#111827;"
    "--fg:#f3f4f6;--muted:#9ca3af;--border:#1f2937;--accent:#3b82f6}}"
    "*{box-sizing:border-box}body{margin:0;font-family:system-ui,-apple-system,"
    "Segoe UI,Roboto,sans-serif;background:var(--bg);color:var(--fg);line-height:1.5}"
    ".wrap{max-width:1040px;margin:0 auto;padding:24px 16px}"
    ".hdr{display:flex;flex-wrap:wrap;justify-content:space-between;align-items:center;"
    "gap:12px;margin-bottom:20px}"
    ".brand{font-size:1.35rem;font-weight:700;letter-spacing:-.02em;margin:0}"
    ".sub{color:var(--muted);font-size:.9rem;margin:2px 0 0}"
    ".card{background:var(--card);border:1px solid var(--border);border-radius:10px;"
    "padding:18px;margin-bottom:18px}"
    ".stats{display:grid;grid-template-columns:repeat(auto-fit,minmax(140px,1fr));"
    "gap:12px;margin-bottom:18px}"
    ".stat{background:var(--card);border:1px solid var(--border);border-radius:10px;"
    "padding:12px 14px}.stat-k{font-size:.75rem;color:var(--muted);text-transform:uppercase}"
    ".stat-v{font-size:1.35rem;font-weight:700;margin-top:2px}"
    ".grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(180px,1fr));gap:10px}"
    "label{display:block;font-size:.8rem;color:var(--muted);margin-bottom:4px}"
    "input,select{width:100%;padding:8px 10px;border:1px solid var(--border);border-radius:6px;"
    "background:var(--bg);color:var(--fg);font-size:.9rem}"
    ".btn{display:inline-block;padding:8px 14px;border-radius:6px;border:1px solid var(--border);"
    "background:var(--card);color:var(--fg);font-size:.85rem;font-weight:600;cursor:pointer;"
    "text-decoration:none}.btn-primary{background:var(--accent);color:var(--accent-fg);"
    "border-color:var(--accent)}.btn-danger{color:var(--danger);border-color:var(--danger)}"
    ".btn-sm{padding:4px 9px;font-size:.78rem}"
    ".alert{padding:10px 14px;border-radius:8px;border:1px solid var(--danger);"
    "color:var(--danger);margin-bottom:16px;font-size:.9rem}"
    "table{width:100%;border-collapse:collapse;font-size:.88rem}"
    "th,td{text-align:left;padding:10px 8px;border-bottom:1px solid var(--border);vertical-align:top}"
    "th{font-size:.75rem;text-transform:uppercase;color:var(--muted)}"
    ".dest{max-width:300px;word-break:break-all;color:var(--muted);font-size:.82rem}"
    ".badge{display:inline-block;padding:2px 8px;border-radius:999px;font-size:.75rem;font-weight:600;"
    "border:1px solid var(--border)}.b-active{color:var(--ok);border-color:var(--ok)}"
    ".b-paused{color:var(--warn);border-color:var(--warn)}.b-expired{color:var(--danger);border-color:var(--danger)}"
    ".actions{display:flex;gap:6px;flex-wrap:wrap}.actions form{margin:0}"
    ".status-card{max-width:520px;margin:64px auto;background:var(--card);border:1px solid var(--border);"
    "border-radius:12px;padding:28px}.code{font-size:.8rem;color:var(--muted);font-weight:700}"
    "code{font-family:ui-monospace,SFMono-Regular,Consolas,monospace;font-size:.85em}"
    "</style>";

static const char *status_label(const LinkRecord *rec) {
    if (rec->paused) return "paused";
    if (store_is_expired(rec)) return "expired";
    return "active";
}

void ui_send_dashboard(socket_t sock, const LinkStore *store,
                       const char *base_url, const char *error_msg) {
    StrBuf sb;
    sb_init(&sb);

    size_t active_cnt = 0, paused_cnt = 0, expired_cnt = 0;
    unsigned long total_clicks = 0;
    for (size_t i = 0; i < store->count; i++) {
        const LinkRecord *r = &store->items[i];
        total_clicks += r->clicks;
        if (r->paused) paused_cnt++;
        else if (store_is_expired(r)) expired_cnt++;
        else active_cnt++;
    }

    sb_append(&sb,
        "<!DOCTYPE html><html lang=\"en\"><head><meta charset=\"utf-8\">"
        "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
        "<title>SnipC — Pure C URL Shortener</title>");
    sb_append(&sb, COMMON_CSS);
    sb_append(&sb,
        "</head><body><main class=\"wrap\">"
        "<header class=\"hdr\"><div><h1 class=\"brand\">SnipC</h1>"
        "<p class=\"sub\">100% Pure C11 URL Shortener &middot; Zero External Dependencies</p></div>"
        "<div class=\"actions\"><a class=\"btn\" href=\"/api/export\">Export CSV</a>"
        "<a class=\"btn\" href=\"/api/health\">API Health</a></div></header>");

    if (error_msg && error_msg[0] != '\0') {
        sb_append(&sb, "<div class=\"alert\">");
        sb_append_html(&sb, error_msg);
        sb_append(&sb, "</div>");
    }

    sb_appendf(&sb,
        "<section class=\"stats\">"
        "<div class=\"stat\"><div class=\"stat-k\">Total Links</div><div class=\"stat-v\">%lu</div></div>"
        "<div class=\"stat\"><div class=\"stat-k\">Active</div><div class=\"stat-v\">%lu</div></div>"
        "<div class=\"stat\"><div class=\"stat-k\">Paused</div><div class=\"stat-v\">%lu</div></div>"
        "<div class=\"stat\"><div class=\"stat-k\">Expired</div><div class=\"stat-v\">%lu</div></div>"
        "<div class=\"stat\"><div class=\"stat-k\">Total Clicks</div><div class=\"stat-v\">%lu</div></div>"
        "</section>",
        (unsigned long)store->count, (unsigned long)active_cnt,
        (unsigned long)paused_cnt, (unsigned long)expired_cnt, total_clicks);

    sb_append(&sb,
        "<section class=\"card\"><h2 style=\"margin:0 0 12px;font-size:1.05rem\">Create Short Link</h2>"
        "<form method=\"POST\" action=\"/ui/shorten\"><div class=\"grid\">"
        "<div style=\"grid-column:1 / -1\"><label for=\"url\">Destination URL *</label>"
        "<input id=\"url\" name=\"url\" type=\"url\" required placeholder=\"https://example.com\"></div>"
        "<div><label for=\"slug\">Custom Alias (optional)</label>"
        "<input id=\"slug\" name=\"slug\" type=\"text\" placeholder=\"docs\"></div>"
        "<div><label for=\"title\">Title</label>"
        "<input id=\"title\" name=\"title\" type=\"text\" placeholder=\"Project Docs\"></div>"
        "<div><label for=\"tag\">Tag</label>"
        "<input id=\"tag\" name=\"tag\" type=\"text\" placeholder=\"Work\"></div>"
        "<div><label for=\"expires_days\">Expires</label>"
        "<select id=\"expires_days\" name=\"expires_days\">"
        "<option value=\"0\">Never</option><option value=\"1\">24 hours</option>"
        "<option value=\"7\">7 days</option><option value=\"30\">30 days</option>"
        "<option value=\"90\">90 days</option></select></div>"
        "<div><label for=\"max_clicks\">Max Clicks (0 = unlimited)</label>"
        "<input id=\"max_clicks\" name=\"max_clicks\" type=\"number\" min=\"0\" value=\"0\"></div>"
        "</div><div style=\"margin-top:12px\">"
        "<button class=\"btn btn-primary\" type=\"submit\">Shorten URL</button></div></form></section>");

    sb_append(&sb, "<section class=\"card\"><h2 style=\"margin:0 0 12px;font-size:1.05rem\">Links</h2>");
    if (store->count == 0) {
        sb_append(&sb, "<p class=\"sub\">No short links yet. Create one above.</p>");
    } else {
        sb_append(&sb,
            "<div style=\"overflow-x:auto\"><table><thead><tr>"
            "<th>Short Link</th><th>Destination</th><th>Tag</th>"
            "<th>Status</th><th>Clicks</th><th>Actions</th>"
            "</tr></thead><tbody>");

        for (size_t i = store->count; i > 0; i--) {
            const LinkRecord *r = &store->items[i - 1];
            const char *st = status_label(r);

            sb_append(&sb, "<tr><td><a href=\"/");
            sb_append_html(&sb, r->slug);
            sb_append(&sb, "\" target=\"_blank\" rel=\"noopener\">/");
            sb_append_html(&sb, r->slug);
            sb_append(&sb, "</a> <a class=\"sub\" href=\"/");
            sb_append_html(&sb, r->slug);
            sb_append(&sb, "+\">(preview)</a>");
            if (r->title[0] != '\0') {
                sb_append(&sb, "<div class=\"sub\">");
                sb_append_html(&sb, r->title);
                sb_append(&sb, "</div>");
            }
            sb_append(&sb, "</td><td class=\"dest\">");
            sb_append_html(&sb, r->target_url);
            sb_append(&sb, "</td><td>");
            if (r->tag[0] != '\0') {
                sb_append(&sb, "<span class=\"badge\">");
                sb_append_html(&sb, r->tag);
                sb_append(&sb, "</span>");
            } else {
                sb_append(&sb, "<span class=\"sub\">&mdash;</span>");
            }
            sb_appendf(&sb, "</td><td><span class=\"badge b-%s\">%s</span></td><td>%lu",
                       st, st, r->clicks);
            if (r->max_clicks > 0) {
                sb_appendf(&sb, " / %lu", r->max_clicks);
            }
            sb_append(&sb, "</td><td class=\"actions\"><form method=\"POST\" action=\"/ui/links/");
            sb_append_html(&sb, r->slug);
            sb_append(&sb, "/toggle\"><button class=\"btn btn-sm\" type=\"submit\">");
            sb_append(&sb, r->paused ? "Resume" : "Pause");
            sb_append(&sb, "</button></form><form method=\"POST\" action=\"/ui/links/");
            sb_append_html(&sb, r->slug);
            sb_append(&sb, "/delete\"><button class=\"btn btn-sm btn-danger\" type=\"submit\">Delete</button>"
                           "</form></td></tr>");
        }
        sb_append(&sb, "</tbody></table></div>");
    }
    sb_append(&sb, "</section>");

    sb_append(&sb, "<section class=\"card\"><h2 style=\"margin:0 0 8px;font-size:1.05rem\">REST API</h2>"
                   "<p class=\"sub\">Base URL: <code>");
    sb_append_html(&sb, base_url);
    sb_append(&sb, "</code> &middot; <code>POST /api/shorten</code> &middot; "
                   "<code>GET /api/links</code> &middot; <code>PATCH /api/links/&lt;slug&gt;</code> &middot; "
                   "<code>DELETE /api/links/&lt;slug&gt;</code> &middot; <code>GET /api/export</code></p></section>");

    sb_append(&sb, "</main></body></html>");

    if (sb.oom || !sb.data) {
        const char *err = "Out of memory";
        http_send_response(sock, 500, "Internal Server Error", "text/plain", err, strlen(err));
    } else {
        http_send_response(sock, error_msg ? 400 : 200, error_msg ? "Bad Request" : "OK",
                           "text/html; charset=utf-8", sb.data, sb.len);
    }
    sb_free(&sb);
}

void ui_send_preview(socket_t sock, const LinkRecord *rec, const char *base_url) {
    StrBuf sb;
    sb_init(&sb);

    const char *st = status_label(rec);
    const char *title = rec->title[0] ? rec->title : "Link Preview";

    sb_append(&sb, "<!DOCTYPE html><html lang=\"en\"><head><meta charset=\"utf-8\">"
                   "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\"><title>Preview /");
    sb_append_html(&sb, rec->slug);
    sb_append(&sb, " — SnipC</title>");
    sb_append(&sb, COMMON_CSS);
    sb_append(&sb, "</head><body><main class=\"status-card\"><div class=\"code\">SAFE PREVIEW &middot; ");
    sb_append(&sb, st);
    sb_append(&sb, "</div><h1 style=\"margin:8px 0\">");
    sb_append_html(&sb, title);
    sb_append(&sb, "</h1><p class=\"sub\">");
    sb_append_html(&sb, base_url);
    sb_append(&sb, "/");
    sb_append_html(&sb, rec->slug);
    sb_append(&sb, "</p><div class=\"card dest\" style=\"margin:14px 0\">");
    sb_append_html(&sb, rec->target_url);
    sb_appendf(&sb, "</div><p class=\"sub\">%lu clicks &middot; Created ", rec->clicks);
    sb_append_html(&sb, rec->created_at);
    sb_append(&sb, "</p><div class=\"actions\" style=\"margin-top:16px\">"
                   "<a class=\"btn\" href=\"/\">SnipC</a>"
                   "<a class=\"btn btn-primary\" href=\"");
    sb_append_html(&sb, rec->target_url);
    sb_append(&sb, "\" rel=\"noopener noreferrer\">Continue to link</a></div></main></body></html>");

    if (!sb.oom && sb.data) {
        http_send_response(sock, 200, "OK", "text/html; charset=utf-8", sb.data, sb.len);
    }
    sb_free(&sb);
}

void ui_send_status(socket_t sock, int code, const char *reason,
                    const char *heading, const char *message) {
    StrBuf sb;
    sb_init(&sb);

    sb_appendf(&sb,
        "<!DOCTYPE html><html lang=\"en\"><head><meta charset=\"utf-8\">"
        "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
        "<title>%d - SnipC</title>", code);
    sb_append(&sb, COMMON_CSS);
    sb_appendf(&sb, "</head><body><main class=\"status-card\"><div class=\"code\">%d</div>"
                    "<h1 style=\"margin:8px 0\">", code);
    sb_append_html(&sb, heading);
    sb_append(&sb, "</h1><p class=\"sub\">");
    sb_append_html(&sb, message);
    sb_append(&sb, "</p><div style=\"margin-top:18px\">"
                   "<a class=\"btn btn-primary\" href=\"/\">Return to SnipC</a></div></main></body></html>");

    if (!sb.oom && sb.data) {
        http_send_response(sock, code, reason, "text/html; charset=utf-8", sb.data, sb.len);
    }
    sb_free(&sb);
}
