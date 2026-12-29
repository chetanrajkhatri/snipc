#include "http.h"
#include "router.h"
#include "store.h"

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
  #pragma comment(lib, "ws2_32.lib")
  #include <ws2tcpip.h>
  static void set_recv_timeout(socket_t s, int seconds) {
      DWORD ms = (DWORD)(seconds * 1000);
      setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char *)&ms, sizeof(ms));
  }
#else
  #include <arpa/inet.h>
  #include <netinet/in.h>
  #include <sys/time.h>
  static void set_recv_timeout(socket_t s, int seconds) {
      struct timeval tv;
      tv.tv_sec = seconds;
      tv.tv_usec = 0;
      setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
  }
#endif

static volatile sig_atomic_t g_running = 1;

static void handle_signal(int sig) {
    (void)sig;
    g_running = 0;
}

static int net_init(void) {
#ifdef _WIN32
    WSADATA wsa;
    return WSAStartup(MAKEWORD(2, 2), &wsa);
#else
    signal(SIGPIPE, SIG_IGN);
    return 0;
#endif
}

static void net_cleanup(void) {
#ifdef _WIN32
    WSACleanup();
#endif
}

static socket_t start_listener(int port) {
    socket_t srv = socket(AF_INET, SOCK_STREAM, 0);
    if (srv == SOCK_INVALID) return SOCK_INVALID;

    int opt = 1;
    setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, (const char *)&opt, sizeof(opt));

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons((unsigned short)port);

    if (bind(srv, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        SOCK_CLOSE(srv);
        return SOCK_INVALID;
    }

    if (listen(srv, 16) != 0) {
        SOCK_CLOSE(srv);
        return SOCK_INVALID;
    }

    return srv;
}

int main(int argc, char *argv[]) {
    int port = 8080;
    const char *db_path = "data/links.db";

    if (argc >= 2) {
        int parsed = atoi(argv[1]);
        if (parsed > 0 && parsed <= 65535) {
            port = parsed;
        } else {
            fprintf(stderr, "Usage: %s [port] [db_path]\n", argv[0]);
            return 1;
        }
    }
    if (argc >= 3) {
        db_path = argv[2];
    }

    signal(SIGINT, handle_signal);
#ifndef _WIN32
    signal(SIGTERM, handle_signal);
#endif

    if (net_init() != 0) {
        fprintf(stderr, "Failed to initialize networking.\n");
        return 1;
    }

    LinkStore store;
    if (store_init(&store, db_path) != 0) {
        fprintf(stderr, "Failed to initialize link store at %s\n", db_path);
        net_cleanup();
        return 1;
    }

    socket_t server_sock = start_listener(port);
    if (server_sock == SOCK_INVALID) {
        fprintf(stderr, "Failed to bind/listen on port %d.\n", port);
        store_free(&store);
        net_cleanup();
        return 1;
    }

    printf("==========================================\n");
    printf("  SnipC - Clean URL Shortener (Pure C)\n");
    printf("  URL:      http://localhost:%d\n", port);
    printf("  Database: %s (%lu links loaded)\n", db_path, (unsigned long)store.count);
    printf("  Press Ctrl+C to stop.\n");
    printf("==========================================\n");
    fflush(stdout);

    char *raw_buf = malloc(HTTP_MAX_REQUEST);
    if (!raw_buf) {
        fprintf(stderr, "Out of memory.\n");
        SOCK_CLOSE(server_sock);
        store_free(&store);
        net_cleanup();
        return 1;
    }

    while (g_running) {
        struct sockaddr_in client_addr;
        socklen_t client_len = (socklen_t)sizeof(client_addr);
        socket_t client_sock = accept(server_sock, (struct sockaddr *)&client_addr, &client_len);
        if (client_sock == SOCK_INVALID) {
            continue;
        }

        set_recv_timeout(client_sock, 5);

        HttpRequest req;
        int rc = http_read_request(client_sock, raw_buf, HTTP_MAX_REQUEST, &req);
        if (rc == 0) {
            printf("[%s] %s\n", req.method, req.path);
            fflush(stdout);
            router_handle(client_sock, &req, &store, port);
        } else if (rc == -2) {
            http_send_json(client_sock, 413, "Payload Too Large",
                           "{\"error\":\"Request too large.\"}");
        } else {
            http_send_json(client_sock, 400, "Bad Request",
                           "{\"error\":\"Malformed HTTP request.\"}");
        }

        SOCK_CLOSE(client_sock);
    }

    printf("\nShutting down SnipC...\n");
    free(raw_buf);
    SOCK_CLOSE(server_sock);
    store_free(&store);
    net_cleanup();
    return 0;
}
