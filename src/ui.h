#ifndef SNIPC_UI_H
#define SNIPC_UI_H

#include "http.h"
#include "store.h"

/* Render and send the pure-C server-side HTML dashboard for GET /. */
void ui_send_dashboard(socket_t sock, const LinkStore *store,
                       const char *base_url, const char *error_msg);

/* Render and send the safe link preview page for GET /<slug>+. */
void ui_send_preview(socket_t sock, const LinkRecord *rec, const char *base_url);

/* Render and send an HTML status page (403, 404, 410, etc.). */
void ui_send_status(socket_t sock, int code, const char *reason,
                    const char *heading, const char *message);

#endif
