#ifndef SNIPC_HTTP_H
#define SNIPC_HTTP_H

#include <stddef.h>

#ifdef _WIN32
  #ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
  #endif
  #include <winsock2.h>
  #include <ws2tcpip.h>
  typedef SOCKET socket_t;
  #define SOCK_INVALID INVALID_SOCKET
  #define SOCK_CLOSE(s) closesocket(s)
#else
  #include <sys/socket.h>
  #include <unistd.h>
  typedef int socket_t;
  #define SOCK_INVALID (-1)
  #define SOCK_CLOSE(s) close(s)
#endif

#define HTTP_MAX_REQUEST 65536
#define HTTP_MAX_METHOD  16
#define HTTP_MAX_PATH    1024
#define HTTP_MAX_HOST    130
#define HTTP_MAX_CTYPE   128

typedef struct {
    char method[HTTP_MAX_METHOD];
    char path[HTTP_MAX_PATH];
    char host[HTTP_MAX_HOST];
    char proto[16];
    char content_type[HTTP_MAX_CTYPE];
    size_t content_length;
    const char *body;
    size_t body_len;
} HttpRequest;

/* Read a complete HTTP/1.1 request from client socket into raw_buf.
 * Returns:
 *   0  on success
 *  -1  on read error / closed / malformed request
 *  -2  if request exceeds buffer (413 Payload Too Large)
 */
int http_read_request(socket_t sock, char *raw_buf, size_t buf_size, HttpRequest *req);

/* Send a full buffer over a TCP socket. Returns 0 on success. */
int http_send_all(socket_t sock, const char *data, size_t len);

/* Send a simple HTTP response with Content-Type and body. */
int http_send_response(socket_t sock, int status_code, const char *reason,
                       const char *content_type, const char *body, size_t body_len);

/* Send a JSON response. */
int http_send_json(socket_t sock, int status_code, const char *reason, const char *json);

/* Send a 302 Found redirect to a clean URL target. */
int http_send_redirect(socket_t sock, const char *location);

/* Send a static file from disk with Content-Type. Returns 0 on success. */
int http_send_file(socket_t sock, const char *filepath, const char *content_type);

#endif
