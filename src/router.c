#include "router.h"
#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void build_base_url(const HttpRequest *req, int port, char *out, size_t out_size) {
    const char *scheme = (str_icmp(req->proto, "https") == 0) ? "https" : "http";
    if (is_valid_host(req->host)) {
        snprintf(out, out_size, "%s://%s", scheme, req->host);
    } else {
        snprintf(out, out_size, "http://localhost:%d", port);
    }
}

static void html_escape(char *dst, size_t dst_size, const char *src) {
    size_t di = 0;
    if (!dst || dst_size == 0) return;
    if (!src) { dst[0] = '\0'; return; }
    for (size_t si = 0; src[si] != '\0' && di + 6 < dst_size; si++) {
        switch (src[si]) {
            case '&':  memcpy(dst + di, "&amp;", 5);  di += 5; break;
            case '<':  memcpy(dst + di, "&lt;", 4);   di += 4; break;
            case '>':  memcpy(dst + di, "&gt;", 4);   di += 4; break;
            case '"':  memcpy(dst + di, "&quot;", 6); di += 6; break;
            default:   dst[di++] = src[si]; break;
        }
    }
    dst[di] = '\0';
}

static const char *link_status_str(const LinkRecord *rec) {
    if (rec->paused) return "paused";
    if (store_is_expired(rec)) return "expired";
    return "active";
}

static void send_preview_page(socket_t sock, const LinkRecord *rec, const char *base_url) {
    char esc_url[MAX_URL_LEN * 2];
    char esc_title[MAX_TITLE_LEN * 2];
    char esc_slug[MAX_SLUG_LEN * 2];
    html_escape(esc_url, sizeof(esc_url), rec->target_url);
    html_escape(esc_title, sizeof(esc_title), rec->title[0] ? rec->title : "Link Preview");
    html_escape(esc_slug, sizeof(esc_slug), rec->slug);

    char html[16384];
    int len = snprintf(html, sizeof(html),
        "<!DOCTYPE html><html lang=\"en\"><head><meta charset=\"utf-8\">"
        "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
        "<title>Preview /%s — SnipC</title>"
        "<link rel=\"stylesheet\" href=\"/static/style.css\">"
        "</head><body class=\"status-body\"><main class=\"status-card preview-card\">"
        "<div class=\"status-code\">SAFE PREVIEW &middot; %s</div>"
        "<h1>%s</h1>"
        "<p class=\"preview-short\">%s/%s</p>"
        "<div class=\"preview-dest\">%s</div>"
        "<div class=\"preview-meta\">%lu clicks &middot; Created %s</div>"
        "<div class=\"preview-actions\">"
        "<a class=\"btn btn-outline\" href=\"/\">SnipC</a>"
        "<a class=\"btn btn-primary\" href=\"%s\" rel=\"noopener noreferrer\">Continue to link</a>"
        "</div></main></body></html>",
        esc_slug, link_status_str(rec), esc_title, base_url, esc_slug,
        esc_url, rec->clicks, rec->created_at, esc_url);
    if (len > 0) {
        http_send_response(sock, 200, "OK", "text/html; charset=utf-8", html, (size_t)len);
    }
}

static void send_status_page(socket_t sock, int code, const char *reason,
                             const char *heading, const char *message) {
    char html[1536];
    int len = snprintf(html, sizeof(html),
        "<!DOCTYPE html><html lang=\"en\"><head><meta charset=\"utf-8\">"
        "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
        "<title>%d - SnipC</title>"
        "<link rel=\"stylesheet\" href=\"/static/style.css\">"
        "</head><body class=\"status-body\"><main class=\"status-card\">"
        "<div class=\"status-code\">%d</div>"
        "<h1>%s</h1><p>%s</p>"
        "<a class=\"btn btn-primary\" href=\"/\">Return to SnipC</a>"
        "</main></body></html>",
        code, code, heading, message);
    if (len < 0) return;
    http_send_response(sock, code, reason, "text/html; charset=utf-8", html, (size_t)len);
}

static int format_link_json(const LinkRecord *rec, const char *base_url, char *out, size_t out_size) {
    char esc_slug[MAX_SLUG_LEN * 2];
    char esc_url[MAX_URL_LEN * 2];
    char esc_title[MAX_TITLE_LEN * 2];
    char esc_tag[MAX_TAG_LEN * 2];
    char esc_time[MAX_TIME_LEN * 2];
    char esc_exp[MAX_TIME_LEN * 2];
    char esc_last[MAX_TIME_LEN * 2];
    char esc_base[260];

    if (json_escape(esc_slug, sizeof(esc_slug), rec->slug) < 0 ||
        json_escape(esc_url, sizeof(esc_url), rec->target_url) < 0 ||
        json_escape(esc_title, sizeof(esc_title), rec->title) < 0 ||
        json_escape(esc_tag, sizeof(esc_tag), rec->tag) < 0 ||
        json_escape(esc_time, sizeof(esc_time), rec->created_at) < 0 ||
        json_escape(esc_exp, sizeof(esc_exp), rec->expires_at) < 0 ||
        json_escape(esc_last, sizeof(esc_last), rec->last_clicked_at) < 0 ||
        json_escape(esc_base, sizeof(esc_base), base_url) < 0) {
        return -1;
    }

    int n = snprintf(out, out_size,
        "{\"slug\":\"%s\",\"short_url\":\"%s/%s\",\"target_url\":\"%s\","
        "\"title\":\"%s\",\"tag\":\"%s\",\"status\":\"%s\","
        "\"clicks\":%lu,\"max_clicks\":%lu,\"paused\":%s,"
        "\"created_at\":\"%s\",\"expires_at\":\"%s\",\"last_clicked_at\":\"%s\"}",
        esc_slug, esc_base, esc_slug, esc_url,
        esc_title, esc_tag, link_status_str(rec),
        rec->clicks, rec->max_clicks, rec->paused ? "true" : "false",
        esc_time, esc_exp, esc_last);
    return (n > 0 && (size_t)n < out_size) ? n : -1;
}

static void handle_health(socket_t sock, const LinkStore *store) {
    char json[160];
    snprintf(json, sizeof(json),
             "{\"status\":\"ok\",\"service\":\"SnipC\",\"links\":%lu}",
             (unsigned long)store->count);
    http_send_json(sock, 200, "OK", json);
}

static void handle_list_links(socket_t sock, const HttpRequest *req,
                              const LinkStore *store, int port) {
    char base_url[160];
    build_base_url(req, port, base_url, sizeof(base_url));

    size_t item_cap = MAX_URL_LEN * 2 + MAX_TITLE_LEN * 2 + MAX_TAG_LEN * 2 + 640;
    size_t cap = store->count * item_cap + 128;
    char *json = malloc(cap);
    if (!json) {
        http_send_json(sock, 500, "Internal Server Error", "{\"error\":\"Out of memory\"}");
        return;
    }

    size_t pos = 0;
    json[pos++] = '[';
    for (size_t i = store->count; i > 0; i--) {
        const LinkRecord *rec = &store->items[i - 1];
        char item[6144];
        int n = format_link_json(rec, base_url, item, sizeof(item));
        if (n < 0 || pos + (size_t)n + 4 >= cap) continue;
        if (pos > 1) json[pos++] = ',';
        memcpy(json + pos, item, (size_t)n);
        pos += (size_t)n;
    }
    json[pos++] = ']';
    json[pos] = '\0';

    http_send_json(sock, 200, "OK", json);
    free(json);
}

static void handle_export_csv(socket_t sock, const HttpRequest *req,
                              const LinkStore *store, int port) {
    char base_url[160];
    build_base_url(req, port, base_url, sizeof(base_url));

    size_t cap = store->count * (MAX_URL_LEN * 2 + 512) + 256;
    char *csv = malloc(cap);
    if (!csv) {
        http_send_json(sock, 500, "Internal Server Error", "{\"error\":\"Out of memory\"}");
        return;
    }

    size_t pos = (size_t)snprintf(csv, cap,
        "slug,short_url,target_url,title,tag,status,clicks,max_clicks,created_at,expires_at,last_clicked_at\n");

    for (size_t i = store->count; i > 0; i--) {
        const LinkRecord *r = &store->items[i - 1];
        char short_url[220];
        char c_url[MAX_URL_LEN * 2];
        char c_title[MAX_TITLE_LEN * 2];
        char c_tag[MAX_TAG_LEN * 2];
        snprintf(short_url, sizeof(short_url), "%s/%s", base_url, r->slug);
        if (csv_escape(c_url, sizeof(c_url), r->target_url) < 0 ||
            csv_escape(c_title, sizeof(c_title), r->title) < 0 ||
            csv_escape(c_tag, sizeof(c_tag), r->tag) < 0) {
            continue;
        }
        int n = snprintf(csv + pos, cap - pos,
            "%s,%s,%s,%s,%s,%s,%lu,%lu,%s,%s,%s\n",
            r->slug, short_url, c_url, c_title, c_tag, link_status_str(r),
            r->clicks, r->max_clicks, r->created_at, r->expires_at, r->last_clicked_at);
        if (n > 0 && pos + (size_t)n < cap) pos += (size_t)n;
    }

    char header[512];
    int hlen = snprintf(header, sizeof(header),
        "HTTP/1.1 200 OK\r\n"
        "Content-Type: text/csv; charset=utf-8\r\n"
        "Content-Disposition: attachment; filename=\"snipc-links.csv\"\r\n"
        "Content-Length: %lu\r\n"
        "X-Content-Type-Options: nosniff\r\n"
        "Connection: close\r\n\r\n",
        (unsigned long)pos);
    if (hlen > 0 && http_send_all(sock, header, (size_t)hlen) == 0) {
        http_send_all(sock, csv, pos);
    }
    free(csv);
}

static void handle_shorten(socket_t sock, const HttpRequest *req,
                           LinkStore *store, int port) {
    char url[MAX_URL_LEN] = {0};
    char custom_slug[MAX_SLUG_LEN] = {0};
    char title[MAX_TITLE_LEN] = {0};
    char tag[MAX_TAG_LEN] = {0};
    char expires_at[MAX_TIME_LEN] = {0};
    long expires_days = 0;
    long max_clicks = 0;

    if (strstr(req->content_type, "application/json") != NULL ||
        (req->body && req->body[0] == '{')) {
        json_get_string(req->body, "url", url, sizeof(url));
        json_get_string(req->body, "slug", custom_slug, sizeof(custom_slug));
        json_get_string(req->body, "title", title, sizeof(title));
        json_get_string(req->body, "tag", tag, sizeof(tag));
        json_get_string(req->body, "expires_at", expires_at, sizeof(expires_at));
        json_get_long(req->body, "expires_days", &expires_days);
        json_get_long(req->body, "max_clicks", &max_clicks);
    } else {
        form_get_value(req->body, "url", url, sizeof(url));
        form_get_value(req->body, "slug", custom_slug, sizeof(custom_slug));
        form_get_value(req->body, "title", title, sizeof(title));
        form_get_value(req->body, "tag", tag, sizeof(tag));
    }

    if (expires_at[0] == '\0' && expires_days > 0 && expires_days <= 3650) {
        format_utc_plus_days(expires_at, sizeof(expires_at), (int)expires_days);
    }
    if (max_clicks < 0) max_clicks = 0;

    if (!is_valid_url(url)) {
        http_send_json(sock, 400, "Bad Request",
                       "{\"error\":\"Please enter a valid http:// or https:// URL.\"}");
        return;
    }
    if (custom_slug[0] != '\0' && !is_valid_slug(custom_slug)) {
        http_send_json(sock, 400, "Bad Request",
                       "{\"error\":\"Custom alias must be 2-32 letters, numbers, '-' or '_' and not a reserved word.\"}");
        return;
    }
    if (!is_valid_iso_time(expires_at)) {
        http_send_json(sock, 400, "Bad Request",
                       "{\"error\":\"Invalid expires_at timestamp; expected YYYY-MM-DDTHH:MM:SSZ.\"}");
        return;
    }

    LinkCreateInput in;
    in.target_url = url;
    in.custom_slug = custom_slug;
    in.title = title;
    in.tag = tag;
    in.expires_at = expires_at;
    in.max_clicks = (unsigned long)max_clicks;

    LinkRecord *created = NULL;
    int rc = store_add(store, &in, &created);
    if (rc == -1) {
        http_send_json(sock, 409, "Conflict",
                       "{\"error\":\"That custom alias is already taken.\"}");
        return;
    }
    if (rc == -3) {
        http_send_json(sock, 400, "Bad Request",
                       "{\"error\":\"Invalid link parameters.\"}");
        return;
    }
    if (rc != 0 || !created) {
        http_send_json(sock, 500, "Internal Server Error",
                       "{\"error\":\"Could not save short link.\"}");
        return;
    }

    char base_url[160];
    build_base_url(req, port, base_url, sizeof(base_url));

    char json[6144];
    if (format_link_json(created, base_url, json, sizeof(json)) < 0) {
        http_send_json(sock, 500, "Internal Server Error",
                       "{\"error\":\"Failed to format response.\"}");
        return;
    }
    http_send_json(sock, 201, "Created", json);
}

static void handle_update(socket_t sock, const HttpRequest *req,
                          const char *slug, LinkStore *store, int port) {
    if (!is_valid_slug(slug)) {
        http_send_json(sock, 400, "Bad Request", "{\"error\":\"Invalid slug.\"}");
        return;
    }
    LinkRecord *rec = store_find(store, slug);
    if (!rec) {
        http_send_json(sock, 404, "Not Found", "{\"error\":\"Link not found.\"}");
        return;
    }

    char url[MAX_URL_LEN] = {0};
    char title[MAX_TITLE_LEN] = {0};
    char tag[MAX_TAG_LEN] = {0};
    char expires_at[MAX_TIME_LEN] = {0};
    long expires_days = 0;
    long max_clicks = 0;
    long paused = 0;

    int has_url = json_get_string(req->body, "url", url, sizeof(url));
    int has_title = json_get_string(req->body, "title", title, sizeof(title));
    int has_tag = json_get_string(req->body, "tag", tag, sizeof(tag));
    int has_exp = json_get_string(req->body, "expires_at", expires_at, sizeof(expires_at));
    int has_exp_days = json_get_long(req->body, "expires_days", &expires_days);
    int has_max = json_get_long(req->body, "max_clicks", &max_clicks);
    int has_paused = json_get_long(req->body, "paused", &paused);

    if (has_exp_days) {
        if (expires_days <= 0) {
            expires_at[0] = '\0';
        } else if (expires_days <= 3650) {
            format_utc_plus_days(expires_at, sizeof(expires_at), (int)expires_days);
        }
        has_exp = 1;
    }
    if (has_max && max_clicks < 0) max_clicks = 0;

    int rc = store_update(store, rec,
                          has_url ? url : NULL,
                          has_title ? title : NULL,
                          has_tag ? tag : NULL,
                          has_exp ? expires_at : NULL,
                          has_max, (unsigned long)max_clicks,
                          has_paused, (int)paused);
    if (rc == -3) {
        http_send_json(sock, 400, "Bad Request", "{\"error\":\"Invalid update values.\"}");
        return;
    }
    if (rc != 0) {
        http_send_json(sock, 500, "Internal Server Error", "{\"error\":\"Could not update link.\"}");
        return;
    }

    char base_url[160];
    build_base_url(req, port, base_url, sizeof(base_url));
    char json[6144];
    if (format_link_json(rec, base_url, json, sizeof(json)) < 0) {
        http_send_json(sock, 500, "Internal Server Error", "{\"error\":\"Failed to format response.\"}");
        return;
    }
    http_send_json(sock, 200, "OK", json);
}

static void handle_delete(socket_t sock, const char *slug, LinkStore *store) {
    if (!is_valid_slug(slug)) {
        http_send_json(sock, 400, "Bad Request", "{\"error\":\"Invalid slug.\"}");
        return;
    }
    if (store_delete(store, slug)) {
        http_send_json(sock, 200, "OK", "{\"deleted\":true}");
    } else {
        http_send_json(sock, 404, "Not Found", "{\"error\":\"Link not found.\"}");
    }
}

void router_handle(socket_t sock, const HttpRequest *req, LinkStore *store, int port) {
    const char *path = req->path;
    const char *method = req->method;

    if (strcmp(method, "GET") == 0 && strcmp(path, "/") == 0) {
        if (http_send_file(sock, "public/index.html", "text/html; charset=utf-8") != 0) {
            const char *msg = "Missing public/index.html";
            http_send_response(sock, 500, "Internal Server Error", "text/plain", msg, strlen(msg));
        }
        return;
    }
    if (strcmp(method, "GET") == 0 && strcmp(path, "/static/style.css") == 0) {
        if (http_send_file(sock, "public/style.css", "text/css; charset=utf-8") != 0) {
            http_send_response(sock, 404, "Not Found", "text/plain", "Not Found", 9);
        }
        return;
    }
    if (strcmp(method, "GET") == 0 && strcmp(path, "/static/app.js") == 0) {
        if (http_send_file(sock, "public/app.js", "application/javascript; charset=utf-8") != 0) {
            http_send_response(sock, 404, "Not Found", "text/plain", "Not Found", 9);
        }
        return;
    }
    if (strcmp(method, "GET") == 0 && strcmp(path, "/favicon.ico") == 0) {
        http_send_response(sock, 204, "No Content", "image/x-icon", NULL, 0);
        return;
    }

    if (strcmp(method, "GET") == 0 && strcmp(path, "/api/health") == 0) {
        handle_health(sock, store);
        return;
    }
    if (strcmp(method, "GET") == 0 && strcmp(path, "/api/links") == 0) {
        handle_list_links(sock, req, store, port);
        return;
    }
    if (strcmp(method, "GET") == 0 && strcmp(path, "/api/export") == 0) {
        handle_export_csv(sock, req, store, port);
        return;
    }
    if (strcmp(method, "POST") == 0 && strcmp(path, "/api/shorten") == 0) {
        handle_shorten(sock, req, store, port);
        return;
    }
    if ((strcmp(method, "PUT") == 0 || strcmp(method, "PATCH") == 0) &&
        strncmp(path, "/api/links/", 11) == 0) {
        handle_update(sock, req, path + 11, store, port);
        return;
    }
    if (strcmp(method, "DELETE") == 0 && strncmp(path, "/api/links/", 11) == 0) {
        handle_delete(sock, path + 11, store);
        return;
    }

    /* Clean short URL redirect & safe preview: GET /<slug> or GET /<slug>+ */
    if (strcmp(method, "GET") == 0 && path[0] == '/' && strchr(path + 1, '/') == NULL) {
        char slug_buf[MAX_SLUG_LEN + 4];
        str_copy(slug_buf, sizeof(slug_buf), path + 1);
        size_t slen = strlen(slug_buf);
        int is_preview = 0;
        if (slen > 1 && slug_buf[slen - 1] == '+') {
            is_preview = 1;
            slug_buf[--slen] = '\0';
        }
        if (is_valid_slug(slug_buf)) {
            LinkRecord *rec = store_find(store, slug_buf);
            if (rec) {
                if (is_preview) {
                    char base_url[160];
                    build_base_url(req, port, base_url, sizeof(base_url));
                    send_preview_page(sock, rec, base_url);
                    return;
                }
                if (rec->paused) {
                    send_status_page(sock, 403, "Forbidden",
                                     "Link paused", "This short link is temporarily paused by its owner.");
                    return;
                }
                if (store_is_expired(rec)) {
                    send_status_page(sock, 410, "Gone",
                                     "Link expired", "This short link has reached its expiration date or click limit.");
                    return;
                }
                store_record_click(store, rec);
                http_send_redirect(sock, rec->target_url);
                return;
            }
        }
        char msg[128];
        snprintf(msg, sizeof(msg), "No short link matches /%s.", is_valid_slug(slug_buf) ? slug_buf : "unknown");
        send_status_page(sock, 404, "Not Found", "Link not found", msg);
        return;
    }

    http_send_json(sock, 404, "Not Found", "{\"error\":\"Route not found.\"}");
}
