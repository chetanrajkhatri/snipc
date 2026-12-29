#ifndef SNIPC_ROUTER_H
#define SNIPC_ROUTER_H

#include "http.h"
#include "store.h"

/* Route a parsed HTTP request and send the appropriate response. */
void router_handle(socket_t sock, const HttpRequest *req, LinkStore *store, int port);

#endif
