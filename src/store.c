#include "store.h"
#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <direct.h>
#define MAKE_DIR(p) _mkdir(p)
#else
#include <sys/stat.h>
#define MAKE_DIR(p) mkdir(p, 0755)
#endif

static void ensure_parent_dir(const char *path) {
    char dir[260];
    str_copy(dir, sizeof(dir), path);
    char *slash = strrchr(dir, '/');
    char *bslash = strrchr(dir, '\\');
    if (bslash && (!slash || bslash > slash)) slash = bslash;
    if (slash) {
        *slash = '\0';
        if (dir[0] != '\0') MAKE_DIR(dir);
    }
}

static int ensure_capacity(LinkStore *store, size_t needed) {
    if (store->capacity >= needed) return 0;
    size_t new_cap = store->capacity == 0 ? 32 : store->capacity * 2;
    while (new_cap < needed) new_cap *= 2;
    LinkRecord *grown = realloc(store->items, new_cap * sizeof(LinkRecord));
    if (!grown) return -1;
    store->items = grown;
    store->capacity = new_cap;
    return 0;
}

static char *next_tab(char **cursor) {
    char *start = *cursor;
    if (!start) return NULL;
    char *tab = strchr(start, '\t');
    if (tab) {
        *tab = '\0';
        *cursor = tab + 1;
    } else {
        *cursor = NULL;
    }
    return start;
}

static int store_load(LinkStore *store) {
    FILE *fp = fopen(store->db_path, "r");
    if (!fp) return 0;

    char line[MAX_SLUG_LEN + MAX_URL_LEN + MAX_TITLE_LEN + MAX_TAG_LEN + MAX_TIME_LEN * 3 + 128];
    while (fgets(line, sizeof(line), fp) != NULL) {
        size_t len = strlen(line);
        while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) {
            line[--len] = '\0';
        }
        if (len == 0) continue;

        /* Backwards-compatible TSV:
         * v1 (4 cols): slug\tclicks\tcreated_at\ttarget_url
         * v2 (10 cols): + \ttitle\ttag\texpires_at\tmax_clicks\tpaused\tlast_clicked_at
         */
        char *cur = line;
        char *slug = next_tab(&cur);
        char *clicks_str = next_tab(&cur);
        char *created_at = next_tab(&cur);
        char *target_url = next_tab(&cur);
        if (!slug || !clicks_str || !created_at || !target_url) continue;

        char *title = next_tab(&cur);
        char *tag = next_tab(&cur);
        char *expires_at = next_tab(&cur);
        char *max_clicks_str = next_tab(&cur);
        char *paused_str = next_tab(&cur);
        char *last_clicked = next_tab(&cur);

        if (!is_valid_slug(slug) || !is_valid_url(target_url)) continue;
        if (store_find(store, slug) != NULL) continue;
        if (ensure_capacity(store, store->count + 1) != 0) {
            fclose(fp);
            return -1;
        }

        LinkRecord *rec = &store->items[store->count++];
        memset(rec, 0, sizeof(*rec));
        str_copy(rec->slug, sizeof(rec->slug), slug);
        str_copy(rec->target_url, sizeof(rec->target_url), target_url);
        str_copy(rec->created_at, sizeof(rec->created_at), created_at);
        rec->clicks = strtoul(clicks_str, NULL, 10);

        if (title) { str_copy(rec->title, sizeof(rec->title), title); sanitize_text(rec->title); }
        if (tag) { str_copy(rec->tag, sizeof(rec->tag), tag); sanitize_text(rec->tag); }
        if (expires_at && is_valid_iso_time(expires_at)) {
            str_copy(rec->expires_at, sizeof(rec->expires_at), expires_at);
        }
        if (max_clicks_str) rec->max_clicks = strtoul(max_clicks_str, NULL, 10);
        if (paused_str) rec->paused = (atoi(paused_str) != 0) ? 1 : 0;
        if (last_clicked && is_valid_iso_time(last_clicked)) {
            str_copy(rec->last_clicked_at, sizeof(rec->last_clicked_at), last_clicked);
        }
    }

    fclose(fp);
    return 0;
}

int store_init(LinkStore *store, const char *db_path) {
    memset(store, 0, sizeof(*store));
    str_copy(store->db_path, sizeof(store->db_path), db_path);
    ensure_parent_dir(store->db_path);
    return store_load(store);
}

void store_free(LinkStore *store) {
    if (!store) return;
    free(store->items);
    store->items = NULL;
    store->count = 0;
    store->capacity = 0;
}

LinkRecord *store_find(LinkStore *store, const char *slug) {
    if (!store || !slug) return NULL;
    for (size_t i = 0; i < store->count; i++) {
        if (str_icmp(store->items[i].slug, slug) == 0) {
            return &store->items[i];
        }
    }
    return NULL;
}

int store_is_expired(const LinkRecord *rec) {
    if (!rec) return 0;
    if (rec->max_clicks > 0 && rec->clicks >= rec->max_clicks) return 1;
    if (rec->expires_at[0] != '\0') {
        char now[MAX_TIME_LEN];
        format_utc_now(now, sizeof(now));
        if (strcmp(now, rec->expires_at) >= 0) return 1;
    }
    return 0;
}

int store_save(const LinkStore *store) {
    char tmp_path[280];
    snprintf(tmp_path, sizeof(tmp_path), "%s.tmp", store->db_path);

    ensure_parent_dir(store->db_path);

    FILE *fp = fopen(tmp_path, "w");
    if (!fp) return -1;

    for (size_t i = 0; i < store->count; i++) {
        const LinkRecord *r = &store->items[i];
        if (fprintf(fp, "%s\t%lu\t%s\t%s\t%s\t%s\t%s\t%lu\t%d\t%s\n",
                    r->slug, r->clicks, r->created_at, r->target_url,
                    r->title, r->tag, r->expires_at, r->max_clicks,
                    r->paused ? 1 : 0, r->last_clicked_at) < 0) {
            fclose(fp);
            remove(tmp_path);
            return -1;
        }
    }

    if (fflush(fp) != 0 || fclose(fp) != 0) {
        remove(tmp_path);
        return -1;
    }

#ifdef _WIN32
    remove(store->db_path);
#endif
    if (rename(tmp_path, store->db_path) != 0) {
        remove(tmp_path);
        return -1;
    }
    return 0;
}

int store_add(LinkStore *store, const LinkCreateInput *in, LinkRecord **out_rec) {
    if (!in || !is_valid_url(in->target_url)) return -3;
    if (in->expires_at && !is_valid_iso_time(in->expires_at)) return -3;

    char chosen_slug[MAX_SLUG_LEN];
    if (in->custom_slug && in->custom_slug[0] != '\0') {
        if (!is_valid_slug(in->custom_slug)) return -3;
        if (store_find(store, in->custom_slug) != NULL) return -1;
        str_copy(chosen_slug, sizeof(chosen_slug), in->custom_slug);
    } else {
        int found_unique = 0;
        for (int attempt = 0; attempt < 32; attempt++) {
            generate_slug(chosen_slug, 6);
            if (!is_reserved_slug(chosen_slug) && store_find(store, chosen_slug) == NULL) {
                found_unique = 1;
                break;
            }
        }
        if (!found_unique) return -2;
    }

    if (ensure_capacity(store, store->count + 1) != 0) return -2;

    LinkRecord *rec = &store->items[store->count++];
    memset(rec, 0, sizeof(*rec));
    str_copy(rec->slug, sizeof(rec->slug), chosen_slug);
    str_copy(rec->target_url, sizeof(rec->target_url), in->target_url);
    format_utc_now(rec->created_at, sizeof(rec->created_at));
    if (in->title) {
        str_copy(rec->title, sizeof(rec->title), in->title);
        sanitize_text(rec->title);
    }
    if (in->tag) {
        str_copy(rec->tag, sizeof(rec->tag), in->tag);
        sanitize_text(rec->tag);
    }
    if (in->expires_at) {
        str_copy(rec->expires_at, sizeof(rec->expires_at), in->expires_at);
    }
    rec->max_clicks = in->max_clicks;
    rec->paused = 0;
    rec->clicks = 0;

    if (store_save(store) != 0) {
        store->count--;
        return -2;
    }

    if (out_rec) *out_rec = rec;
    return 0;
}

int store_update(LinkStore *store, LinkRecord *rec,
                 const char *new_url, const char *new_title, const char *new_tag,
                 const char *new_expires_at, int set_max_clicks, unsigned long max_clicks,
                 int set_paused, int paused) {
    if (!store || !rec) return -3;
    if (new_url && !is_valid_url(new_url)) return -3;
    if (new_expires_at && !is_valid_iso_time(new_expires_at)) return -3;

    if (new_url) str_copy(rec->target_url, sizeof(rec->target_url), new_url);
    if (new_title) {
        str_copy(rec->title, sizeof(rec->title), new_title);
        sanitize_text(rec->title);
    }
    if (new_tag) {
        str_copy(rec->tag, sizeof(rec->tag), new_tag);
        sanitize_text(rec->tag);
    }
    if (new_expires_at) {
        str_copy(rec->expires_at, sizeof(rec->expires_at), new_expires_at);
    }
    if (set_max_clicks) rec->max_clicks = max_clicks;
    if (set_paused) rec->paused = paused ? 1 : 0;

    return store_save(store);
}

int store_record_click(LinkStore *store, LinkRecord *rec) {
    if (!store || !rec) return -1;
    rec->clicks++;
    format_utc_now(rec->last_clicked_at, sizeof(rec->last_clicked_at));
    return store_save(store);
}

int store_delete(LinkStore *store, const char *slug) {
    if (!store || !slug) return 0;
    for (size_t i = 0; i < store->count; i++) {
        if (str_icmp(store->items[i].slug, slug) == 0) {
            for (size_t j = i; j + 1 < store->count; j++) {
                store->items[j] = store->items[j + 1];
            }
            store->count--;
            store_save(store);
            return 1;
        }
    }
    return 0;
}
