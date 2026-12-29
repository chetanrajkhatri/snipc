#include "http.h"
#include "store.h"
#include "util.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int starts_with_icase(const char *s, const char *prefix) {
    while (*prefix) {
        if (tolower((unsigned char)*s) != tolower((unsigned char)*prefix)) {
            return 0;
        }
        s++;
        prefix++;
    }
    return 1;
}

static void trim_ws(char *s) {
    size_t len = strlen(s);
    while (len > 0 && (s[len - 1] == ' ' || s[len - 1] == '\t' ||
                       s[len - 1] == '\r' || s[len - 1] == '\n')) {
        s[--len] = '\0';
    }
    size_t start = 0;
    while (s[start] == ' ' || s[start] == '\t') start++;
    if (start > 0) memmove(s, s + start, strlen(s + start) + 1);
}

static int parse_headers(char *header_block, HttpRequest *req) {
    char *line = header_block;
    char *line_end = strstr(line, "\r\n");
    if (!line_end) return -1;
    *line_end = '\0';

    /* Request line: METHOD SP REQUEST_TARGET SP HTTP/1.x */
    char *sp1 = strchr(line, ' ');
    if (!sp1) return -1;
    *sp1 = '\0';
    char *target = sp1 + 1;
    char *sp2 = strchr(target, ' ');
    if (!sp2) return -1;
    *sp2 = '\0';

    str_copy(req->method, sizeof(req->method), line);

    /* Strip query string from path so routing stays clean. */
    char *q = strchr(target, '?');
    if (q) *q = '\0';
    str_copy(req->path, sizeof(req->path), target);

    /* Parse header lines */
    line = line_end + 2;
    while (*line != '\0') {
        line_end = strstr(line, "\r\n");
        if (line_end) *line_end = '\0';

        char *colon = strchr(line, ':');
        if (colon) {
            *colon = '\0';
            char *val = colon + 1;
            trim_ws(val);

            if (starts_with_icase(line, "Content-Length") && line[14] == '\0') {
                char *endptr = NULL;
                long cl = strtol(val, &endptr, 10);
                if (endptr == val || *endptr != '\0' || cl < 0) return -1;
                req->content_length = (size_t)cl;
            } else if (starts_with_icase(line, "Content-Type") && line[12] == '\0') {
                str_copy(req->content_type, sizeof(req->content_type), val);
            } else if (starts_with_icase(line, "Host") && line[4] == '\0') {
                str_copy(req->host, sizeof(req->host), val);
            } else if (starts_with_icase(line, "X-Forwarded-Proto") && line[17] == '\0') {
                str_copy(req->proto, sizeof(req->proto), val);
            }
        }

        if (!line_end) break;
        line = line_end + 2;
    }

    return (req->method[0] != '\0' && req->path[0] == '/') ? 0 : -1;
}

int http_read_request(socket_t sock, char *raw_buf, size_t buf_size, HttpRequest *req) {
    memset(req, 0, sizeof(*req));
    size_t total = 0;
    char *header_end = NULL;

    while (total + 1 < buf_size) {
        int n = (int)recv(sock, raw_buf + total, (int)(buf_size - total - 1), 0);
        if (n <= 0) return -1;
        total += (size_t)n;
        raw_buf[total] = '\0';

        header_end = strstr(raw_buf, "\r\n\r\n");
        if (header_end) break;
    }

    if (!header_end) return -2;

    size_t header_len = (size_t)(header_end - raw_buf);
    *header_end = '\0';
    if (parse_headers(raw_buf, req) != 0) return -1;

    size_t body_offset = header_len + 4;
    if (req->content_length >= buf_size ||
        body_offset >= buf_size ||
        req->content_length >= buf_size - body_offset) {
        return -2;
    }

    while (total < body_offset + req->content_length) {
        int n = (int)recv(sock, raw_buf + total,
                          (int)(body_offset + req->content_length - total), 0);
        if (n <= 0) return -1;
        total += (size_t)n;
    }

    raw_buf[body_offset + req->content_length] = '\0';
    req->body = raw_buf + body_offset;
    req->body_len = req->content_length;
    return 0;
}

int http_send_all(socket_t sock, const char *data, size_t len) {
    size_t sent = 0;
    while (sent < len) {
        int n = (int)send(sock, data + sent, (int)(len - sent), 0);
        if (n <= 0) return -1;
        sent += (size_t)n;
    }
    return 0;
}

int http_send_response(socket_t sock, int status_code, const char *reason,
                       const char *content_type, const char *body, size_t body_len) {
    char header[1024];
    int hlen = snprintf(header, sizeof(header),
        "HTTP/1.1 %d %s\r\n"
        "Content-Type: %s\r\n"
        "Content-Length: %lu\r\n"
        "X-Content-Type-Options: nosniff\r\n"
        "Connection: close\r\n"
        "\r\n",
        status_code, reason, content_type, (unsigned long)body_len);
    if (hlen <= 0 || (size_t)hlen >= sizeof(header)) return -1;

    if (http_send_all(sock, header, (size_t)hlen) != 0) return -1;
    if (body && body_len > 0) {
        return http_send_all(sock, body, body_len);
    }
    return 0;
}

int http_send_json(socket_t sock, int status_code, const char *reason, const char *json) {
    return http_send_response(sock, status_code, reason,
                              "application/json; charset=utf-8", json, strlen(json));
}

int http_send_redirect(socket_t sock, const char *location) {
    const char *body = "Redirecting...\n";
    char header[MAX_URL_LEN + 512];
    int hlen = snprintf(header, sizeof(header),
        "HTTP/1.1 302 Found\r\n"
        "Location: %s\r\n"
        "Cache-Control: no-store\r\n"
        "Content-Type: text/plain; charset=utf-8\r\n"
        "Content-Length: %lu\r\n"
        "Connection: close\r\n"
        "\r\n",
        location, (unsigned long)strlen(body));
    if (hlen <= 0 || (size_t)hlen >= sizeof(header)) return -1;
    if (http_send_all(sock, header, (size_t)hlen) != 0) return -1;
    return http_send_all(sock, body, strlen(body));
}

int http_send_file(socket_t sock, const char *filepath, const char *content_type) {
    FILE *fp = fopen(filepath, "rb");
    if (!fp) return -1;

    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return -1;
    }
    long size = ftell(fp);
    if (size < 0 || size > 10 * 1024 * 1024) {
        fclose(fp);
        return -1;
    }
    rewind(fp);

    char *buf = malloc((size_t)size + 1);
    if (!buf) {
        fclose(fp);
        return -1;
    }

    size_t nread = fread(buf, 1, (size_t)size, fp);
    fclose(fp);
    if (nread != (size_t)size) {
        free(buf);
        return -1;
    }

    int rc = http_send_response(sock, 200, "OK", content_type, buf, nread);
    free(buf);
    return rc;
}
