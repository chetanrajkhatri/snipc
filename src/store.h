#ifndef SNIPC_STORE_H
#define SNIPC_STORE_H

#include <stddef.h>

#define MAX_SLUG_LEN  33
#define MAX_URL_LEN   2049
#define MAX_TITLE_LEN 129
#define MAX_TAG_LEN   33
#define MAX_TIME_LEN  32

typedef struct {
    char slug[MAX_SLUG_LEN];
    char target_url[MAX_URL_LEN];
    char created_at[MAX_TIME_LEN];
    char title[MAX_TITLE_LEN];
    char tag[MAX_TAG_LEN];
    char expires_at[MAX_TIME_LEN];
    char last_clicked_at[MAX_TIME_LEN];
    unsigned long clicks;
    unsigned long max_clicks;
    int paused;
} LinkRecord;

typedef struct {
    LinkRecord *items;
    size_t count;
    size_t capacity;
    char db_path[260];
} LinkStore;

typedef struct {
    const char *target_url;
    const char *custom_slug;
    const char *title;
    const char *tag;
    const char *expires_at;
    unsigned long max_clicks;
} LinkCreateInput;

/* Initialize store and load existing records from db_path (if present). */
int store_init(LinkStore *store, const char *db_path);

/* Free allocated memory. */
void store_free(LinkStore *store);

/* Find link by slug (case-insensitive check). Returns NULL if missing. */
LinkRecord *store_find(LinkStore *store, const char *slug);

/* Return 1 if record is expired (by date or click limit), 0 otherwise. */
int store_is_expired(const LinkRecord *rec);

/* Add a new link record. Returns:
 *   0  on success
 *  -1  if custom_slug already exists (conflict)
 *  -2  if memory/save error
 *  -3  if invalid url/slug/expires_at
 */
int store_add(LinkStore *store, const LinkCreateInput *in, LinkRecord **out_rec);

/* Update editable fields on an existing link and persist. */
int store_update(LinkStore *store, LinkRecord *rec,
                 const char *new_url, const char *new_title, const char *new_tag,
                 const char *new_expires_at, int set_max_clicks, unsigned long max_clicks,
                 int set_paused, int paused);

/* Increment click count, update last_clicked_at, and persist. */
int store_record_click(LinkStore *store, LinkRecord *rec);

/* Delete a link by slug. Returns 1 if deleted, 0 if not found. */
int store_delete(LinkStore *store, const char *slug);

/* Save all records atomically to disk. Returns 0 on success. */
int store_save(const LinkStore *store);

#endif
