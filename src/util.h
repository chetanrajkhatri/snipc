#ifndef SNIPC_UTIL_H
#define SNIPC_UTIL_H

#include <stddef.h>

/* Copy src into dst safely, always NUL-terminating if dst_size > 0. */
void str_copy(char *dst, size_t dst_size, const char *src);

/* Case-insensitive ASCII string comparison. Returns 0 if equal. */
int str_icmp(const char *a, const char *b);

/* Generate a random Base62 slug of length len (writes len + 1 bytes). */
void generate_slug(char *out, size_t len);

/* Validate target URL: must start with http:// or https://, no control chars. */
int is_valid_url(const char *url);

/* Validate slug: 2..32 chars, [a-zA-Z0-9_-], not reserved. */
int is_valid_slug(const char *slug);

/* Return 1 if slug is reserved by the server routing table. */
int is_reserved_slug(const char *slug);

/* Validate HTTP Host header (only [a-zA-Z0-9.:-], non-empty). */
int is_valid_host(const char *host);

/* Remove control chars/tabs/newlines in-place and trim outer whitespace. */
void sanitize_text(char *s);

/* URL-decode application/x-www-form-urlencoded input ('+' -> ' ', %XX -> byte). */
void url_decode(char *dst, size_t dst_size, const char *src);

/* Extract a value for `key` from a form-urlencoded body. Returns 1 if found. */
int form_get_value(const char *body, const char *key, char *out, size_t out_size);

/* Extract a string value for `key` from a flat JSON object. Returns 1 if found. */
int json_get_string(const char *json, const char *key, char *out, size_t out_size);

/* Extract an integer or boolean (0/1) value for `key` from a flat JSON object. Returns 1 if found. */
int json_get_long(const char *json, const char *key, long *out_val);

/* Escape src as a JSON string body (without outer quotes). Returns bytes written or -1 on truncation. */
int json_escape(char *dst, size_t dst_size, const char *src);

/* Escape src as a CSV field (surrounded by quotes if needed). */
int csv_escape(char *dst, size_t dst_size, const char *src);

/* Format current UTC time as ISO-8601 string (e.g. 2026-12-28T13:20:00Z). */
void format_utc_now(char *out, size_t out_size);

/* Format UTC time + add_days as ISO-8601 string. */
void format_utc_plus_days(char *out, size_t out_size, int add_days);

/* Validate basic ISO-8601 UTC timestamp format (YYYY-MM-DDTHH:MM:SSZ) or empty string. */
int is_valid_iso_time(const char *s);

#endif
