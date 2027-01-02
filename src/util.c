#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif

#include "util.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#include <process.h>
#define GETPID _getpid
#else
#include <unistd.h>
#define GETPID getpid
#endif

static const char BASE62[] =
    "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ";

static int g_rng_seeded = 0;

void str_copy(char *dst, size_t dst_size, const char *src) {
    if (!dst || dst_size == 0) return;
    if (!src) {
        dst[0] = '\0';
        return;
    }
    snprintf(dst, dst_size, "%s", src);
}

int str_icmp(const char *a, const char *b) {
    while (*a && *b) {
        int ca = tolower((unsigned char)*a);
        int cb = tolower((unsigned char)*b);
        if (ca != cb) return ca - cb;
        a++;
        b++;
    }
    return tolower((unsigned char)*a) - tolower((unsigned char)*b);
}

void sanitize_text(char *s) {
    if (!s) return;
    size_t r = 0, w = 0;
    while (s[r] != '\0') {
        unsigned char c = (unsigned char)s[r++];
        if (c == '\t' || c == '\r' || c == '\n') {
            s[w++] = ' ';
        } else if (c >= 0x20 && c != 0x7f) {
            s[w++] = (char)c;
        }
    }
    s[w] = '\0';
    while (w > 0 && s[w - 1] == ' ') s[--w] = '\0';
    size_t start = 0;
    while (s[start] == ' ') start++;
    if (start > 0) memmove(s, s + start, strlen(s + start) + 1);
}

static void seed_rng_once(void) {
    if (g_rng_seeded) return;
    unsigned int seed = (unsigned int)time(NULL);
    seed ^= (unsigned int)GETPID() * 2654435761u;
    seed ^= (unsigned int)clock();
    srand(seed);
    g_rng_seeded = 1;
}

void generate_slug(char *out, size_t len) {
    static unsigned int counter = 0;
    seed_rng_once();
    counter++;
    unsigned int mix = (unsigned int)rand() ^ (counter * 1103515245u) ^ (unsigned int)time(NULL);
    for (size_t i = 0; i < len; i++) {
        mix = mix * 1664525u + 1013904223u + (unsigned int)rand();
        out[i] = BASE62[mix % 62u];
    }
    out[len] = '\0';
}

int is_valid_url(const char *url) {
    if (!url || url[0] == '\0') return 0;

    size_t len = strlen(url);
    if (len < 10 || len > 2048) return 0;

    int is_http = (strncmp(url, "http://", 7) == 0);
    int is_https = (strncmp(url, "https://", 8) == 0);
    if (!is_http && !is_https) return 0;

    const char *host = url + (is_https ? 8 : 7);
    if (*host == '\0' || *host == '/' || *host == '?' || *host == '#') return 0;

    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)url[i];
        if (c <= 0x20 || c == 0x7f) return 0;
    }
    return 1;
}

int is_reserved_slug(const char *slug) {
    static const char *const RESERVED[] = {
        "api", "static", "health", "favicon.ico", "robots.txt",
        "index.html", "admin", "new", "shorten", "links", "export", NULL
    };
    for (int i = 0; RESERVED[i] != NULL; i++) {
        if (str_icmp(slug, RESERVED[i]) == 0) return 1;
    }
    return 0;
}

int is_valid_slug(const char *slug) {
    if (!slug) return 0;
    size_t len = strlen(slug);
    if (len < 2 || len > 32) return 0;
    if (is_reserved_slug(slug)) return 0;

    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)slug[i];
        if (!isalnum(c) && c != '-' && c != '_') return 0;
    }
    return 1;
}

int is_valid_host(const char *host) {
    if (!host || host[0] == '\0') return 0;
    size_t len = strlen(host);
    if (len > 128) return 0;
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)host[i];
        if (!isalnum(c) && c != '.' && c != ':' && c != '-') return 0;
    }
    return 1;
}

static int hex_val(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

void url_decode(char *dst, size_t dst_size, const char *src) {
    size_t di = 0;
    if (!dst || dst_size == 0) return;
    if (!src) {
        dst[0] = '\0';
        return;
    }

    for (size_t si = 0; src[si] != '\0' && di + 1 < dst_size; si++) {
        if (src[si] == '+') {
            dst[di++] = ' ';
        } else if (src[si] == '%' && src[si + 1] && src[si + 2]) {
            int hi = hex_val(src[si + 1]);
            int lo = hex_val(src[si + 2]);
            if (hi >= 0 && lo >= 0) {
                dst[di++] = (char)((hi << 4) | lo);
                si += 2;
            } else {
                dst[di++] = src[si];
            }
        } else {
            dst[di++] = src[si];
        }
    }
    dst[di] = '\0';
}

int form_get_value(const char *body, const char *key, char *out, size_t out_size) {
    if (!body || !key || !out || out_size == 0) return 0;
    size_t key_len = strlen(key);
    const char *p = body;

    while (*p) {
        const char *amp = strchr(p, '&');
        size_t pair_len = amp ? (size_t)(amp - p) : strlen(p);
        const char *eq = memchr(p, '=', pair_len);

        if (eq) {
            size_t cur_key_len = (size_t)(eq - p);
            if (cur_key_len == key_len && strncmp(p, key, key_len) == 0) {
                size_t val_len = pair_len - cur_key_len - 1;
                char raw[4096];
                if (val_len >= sizeof(raw)) val_len = sizeof(raw) - 1;
                memcpy(raw, eq + 1, val_len);
                raw[val_len] = '\0';
                url_decode(out, out_size, raw);
                return 1;
            }
        }

        if (!amp) break;
        p = amp + 1;
    }
    return 0;
}

static const char *skip_json_string(const char *p) {
    /* p must point at opening '"' */
    if (!p || *p != '"') return p;
    p++;
    while (*p) {
        if (*p == '\\' && p[1]) {
            p += 2;
        } else if (*p == '"') {
            return p + 1;
        } else {
            p++;
        }
    }
    return p;
}

static const char *find_json_value(const char *json, const char *key) {
    if (!json || !key) return NULL;
    size_t key_len = strlen(key);
    if (key_len == 0) return NULL;

    const char *p = json;
    int depth = 0;

    while (*p) {
        if (*p == '{') {
            depth++;
            p++;
        } else if (*p == '}') {
            if (depth > 0) depth--;
            p++;
        } else if (*p == '"') {
            const char *str_start = p + 1;
            const char *after_str = skip_json_string(p);
            if (after_str > str_start && after_str[-1] == '"' && depth == 1) {
                size_t raw_len = (size_t)((after_str - 1) - str_start);
                const char *after = after_str;
                while (*after == ' ' || *after == '\t' || *after == '\r' || *after == '\n') {
                    after++;
                }
                if (*after == ':' && raw_len == key_len &&
                    strncmp(str_start, key, key_len) == 0) {
                    after++;
                    while (*after == ' ' || *after == '\t' || *after == '\r' || *after == '\n') {
                        after++;
                    }
                    return after;
                }
            }
            p = after_str;
        } else {
            p++;
        }
    }
    return NULL;
}

int json_get_string(const char *json, const char *key, char *out, size_t out_size) {
    if (!out || out_size == 0) return 0;
    const char *after = find_json_value(json, key);
    if (!after || *after != '"') return 0;
    after++;

    size_t di = 0;
    while (*after && *after != '"' && di + 1 < out_size) {
        if (*after == '\\' && after[1]) {
            after++;
            switch (*after) {
                case '"':  out[di++] = '"';  break;
                case '\\': out[di++] = '\\'; break;
                case '/':  out[di++] = '/';  break;
                case 'n':  out[di++] = '\n'; break;
                case 'r':  out[di++] = '\r'; break;
                case 't':  out[di++] = '\t'; break;
                default:   out[di++] = *after; break;
            }
        } else {
            out[di++] = *after;
        }
        after++;
    }
    out[di] = '\0';
    return (*after == '"');
}

int json_get_long(const char *json, const char *key, long *out_val) {
    if (!out_val) return 0;
    const char *after = find_json_value(json, key);
    if (!after) return 0;
    if (strncmp(after, "true", 4) == 0) {
        *out_val = 1;
        return 1;
    }
    if (strncmp(after, "false", 5) == 0) {
        *out_val = 0;
        return 1;
    }
    if (*after == '"') {
        char buf[32];
        if (!json_get_string(json, key, buf, sizeof(buf))) return 0;
        if (buf[0] == '\0') return 0;
        char *endp = NULL;
        long v = strtol(buf, &endp, 10);
        if (endp == buf || *endp != '\0') return 0;
        *out_val = v;
        return 1;
    }
    char *endp = NULL;
    long v = strtol(after, &endp, 10);
    if (endp == after) return 0;
    *out_val = v;
    return 1;
}

int json_escape(char *dst, size_t dst_size, const char *src) {
    size_t di = 0;
    if (!dst || dst_size == 0) return -1;
    if (!src) {
        dst[0] = '\0';
        return 0;
    }

    for (size_t si = 0; src[si] != '\0'; si++) {
        unsigned char c = (unsigned char)src[si];
        const char *esc = NULL;
        char ubuf[8];

        switch (c) {
            case '"':  esc = "\\\""; break;
            case '\\': esc = "\\\\"; break;
            case '\b': esc = "\\b";  break;
            case '\f': esc = "\\f";  break;
            case '\n': esc = "\\n";  break;
            case '\r': esc = "\\r";  break;
            case '\t': esc = "\\t";  break;
            default:
                if (c < 0x20) {
                    snprintf(ubuf, sizeof(ubuf), "\\u%04x", c);
                    esc = ubuf;
                }
                break;
        }

        if (esc) {
            size_t elen = strlen(esc);
            if (di + elen >= dst_size) return -1;
            memcpy(dst + di, esc, elen);
            di += elen;
        } else {
            if (di + 1 >= dst_size) return -1;
            dst[di++] = (char)c;
        }
    }
    dst[di] = '\0';
    return (int)di;
}

int csv_escape(char *dst, size_t dst_size, const char *src) {
    if (!dst || dst_size < 3) return -1;
    if (!src) src = "";
    size_t di = 0;
    dst[di++] = '"';
    for (size_t si = 0; src[si] != '\0'; si++) {
        char c = src[si];
        if (c == '"') {
            if (di + 3 >= dst_size) return -1;
            dst[di++] = '"';
            dst[di++] = '"';
        } else {
            if (di + 2 >= dst_size) return -1;
            dst[di++] = (c == '\r' || c == '\n') ? ' ' : c;
        }
    }
    dst[di++] = '"';
    dst[di] = '\0';
    return (int)di;
}

static void format_utc_time(char *out, size_t out_size, time_t ts) {
    if (!out || out_size == 0) return;
    struct tm tbuf;
#ifdef _WIN32
    if (gmtime_s(&tbuf, &ts) != 0) {
        out[0] = '\0';
        return;
    }
#else
    if (gmtime_r(&ts, &tbuf) == NULL) {
        out[0] = '\0';
        return;
    }
#endif
    strftime(out, out_size, "%Y-%m-%dT%H:%M:%SZ", &tbuf);
}

void format_utc_now(char *out, size_t out_size) {
    format_utc_time(out, out_size, time(NULL));
}

void format_utc_plus_days(char *out, size_t out_size, int add_days) {
    time_t ts = time(NULL) + (time_t)add_days * 86400;
    format_utc_time(out, out_size, ts);
}

int is_valid_iso_time(const char *s) {
    if (!s || s[0] == '\0') return 1;
    if (strlen(s) != 20) return 0;
    for (int i = 0; i < 20; i++) {
        if (i == 4 || i == 7) { if (s[i] != '-') return 0; }
        else if (i == 10) { if (s[i] != 'T') return 0; }
        else if (i == 13 || i == 16) { if (s[i] != ':') return 0; }
        else if (i == 19) { if (s[i] != 'Z') return 0; }
        else if (!isdigit((unsigned char)s[i])) return 0;
    }
    return 1;
}
