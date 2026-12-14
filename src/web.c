#include "calc.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET sock_t;
#define INVALID_SOCK INVALID_SOCKET
#define close_sock closesocket
#else
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
typedef int sock_t;
#define INVALID_SOCK (-1)
#define close_sock close
#endif

static void url_decode(const char *src, char *dst, size_t dst_sz) {
    size_t di = 0;
    for (size_t si = 0; src[si] && di + 1 < dst_sz; si++) {
        if (src[si] == '%' && isxdigit((unsigned char)src[si + 1]) && isxdigit((unsigned char)src[si + 2])) {
            char hex[3] = { src[si + 1], src[si + 2], '\0' };
            dst[di++] = (char)strtol(hex, NULL, 16);
            si += 2;
        } else if (src[si] == '+') {
            dst[di++] = ' ';
        } else {
            dst[di++] = src[si];
        }
    }
    dst[di] = '\0';
}

static void extract_json_expr(const char *body, char *out, size_t out_sz) {
    out[0] = '\0';
    const char *k = strstr(body, "\"expr\"");
    if (!k) return;
    const char *colon = strchr(k + 6, ':');
    if (!colon) return;
    const char *q1 = strchr(colon + 1, '"');
    if (!q1) return;
    q1++;
    size_t di = 0;
    for (const char *p = q1; *p && di + 1 < out_sz; p++) {
        if (*p == '\\' && p[1]) {
            p++;
            switch (*p) {
                case 'n':  out[di++] = '\n'; break;
                case 'r':  out[di++] = '\r'; break;
                case 't':  out[di++] = '\t'; break;
                case '"':  out[di++] = '"';  break;
                case '\\': out[di++] = '\\'; break;
                default:   out[di++] = *p;   break;
            }
        } else if (*p == '"') {
            break;
        } else {
            out[di++] = *p;
        }
    }
    out[di] = '\0';
}

static char *json_escape(const char *s) {
    if (!s) s = "";
    size_t len = strlen(s);
    char *out = (char *)malloc(len * 6 + 3);
    if (!out) return NULL;
    size_t j = 0;
    out[j++] = '"';
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)s[i];
        switch (c) {
            case '"':  out[j++] = '\\'; out[j++] = '"';  break;
            case '\\': out[j++] = '\\'; out[j++] = '\\'; break;
            case '\b': out[j++] = '\\'; out[j++] = 'b';  break;
            case '\f': out[j++] = '\\'; out[j++] = 'f';  break;
            case '\n': out[j++] = '\\'; out[j++] = 'n';  break;
            case '\r': out[j++] = '\\'; out[j++] = 'r';  break;
            case '\t': out[j++] = '\\'; out[j++] = 't';  break;
            default:
                if (c < 0x20) {
                    j += (size_t)sprintf(out + j, "\\u%04x", c);
                } else {
                    out[j++] = (char)c;
                }
                break;
        }
    }
    out[j++] = '"';
    out[j] = '\0';
    return out;
}

static void send_all(sock_t client, const char *buf, size_t len) {
    size_t sent = 0;
    while (sent < len) {
        int n = send(client, buf + sent, (int)(len - sent), 0);
        if (n <= 0) break;
        sent += (size_t)n;
    }
}

static void send_response(sock_t client, int status, const char *status_text,
                          const char *content_type, const char *body, size_t body_len) {
    char hdr[512];
    int hlen = snprintf(hdr, sizeof(hdr),
        "HTTP/1.1 %d %s\r\n"
        "Content-Type: %s\r\n"
        "Content-Length: %zu\r\n"
        "Access-Control-Allow-Origin: *\r\n"
        "Connection: close\r\n\r\n",
        status, status_text, content_type, body_len);
    if (hlen > 0) send_all(client, hdr, (size_t)hlen);
    if (body && body_len > 0) send_all(client, body, body_len);
}

static void serve_index_html(sock_t client) {
    const char *paths[] = { "web/index.html", "../web/index.html", "index.html", NULL };
    FILE *fp = NULL;
    for (int i = 0; paths[i]; i++) {
        fp = fopen(paths[i], "rb");
        if (fp) break;
    }
    if (!fp) {
        const char *msg = "<h1>web/index.html not found</h1><p>Run calc-pro from the C-Calculator root folder.</p>";
        send_response(client, 404, "Not Found", "text/html; charset=utf-8", msg, strlen(msg));
        return;
    }
    fseek(fp, 0, SEEK_END);
    long sz = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (sz < 0) {
        fclose(fp);
        return;
    }
    char *data = (char *)malloc((size_t)sz + 1);
    if (!data) {
        fclose(fp);
        return;
    }
    size_t rd = fread(data, 1, (size_t)sz, fp);
    fclose(fp);
    send_response(client, 200, "OK", "text/html; charset=utf-8", data, rd);
    free(data);
}

static void handle_client(sock_t client) {
    char req[16384];
    int total = 0;
    while (total < (int)sizeof(req) - 1) {
        int n = recv(client, req + total, (int)sizeof(req) - 1 - total, 0);
        if (n <= 0) break;
        total += n;
        req[total] = '\0';
        char *hdr_end = strstr(req, "\r\n\r\n");
        if (hdr_end) {
            int cl = 0;
            const char *cl_hdr = strstr(req, "Content-Length:");
            if (!cl_hdr) cl_hdr = strstr(req, "content-length:");
            if (cl_hdr && cl_hdr < hdr_end) {
                cl = atoi(cl_hdr + 15);
            }
            int body_have = total - (int)((hdr_end + 4) - req);
            if (body_have >= cl) break;
        }
    }
    if (total <= 0) return;

    char method[16] = {0};
    char path[2048] = {0};
    if (sscanf(req, "%15s %2047s", method, path) != 2) return;

    if (strcmp(method, "OPTIONS") == 0) {
        send_response(client, 204, "No Content", "text/plain", "", 0);
        return;
    }

    if (strcmp(path, "/") == 0 || strcmp(path, "/index.html") == 0) {
        serve_index_html(client);
        return;
    }

    char expr_buf[MAXLINE];
    expr_buf[0] = '\0';

    if (strncmp(path, "/api/eval", 9) == 0 || strncmp(path, "/eval", 5) == 0) {
        char *q = strchr(path, '?');
        if (q) {
            const char *ep = strstr(q + 1, "expr=");
            if (ep) url_decode(ep + 5, expr_buf, sizeof(expr_buf));
        }
        if (!expr_buf[0] && strcmp(method, "POST") == 0) {
            char *body = strstr(req, "\r\n\r\n");
            if (body) extract_json_expr(body + 4, expr_buf, sizeof(expr_buf));
        }

        calc_capture_start();
        run_line(expr_buf);
        char *captured = calc_capture_stop();

        char *esc = json_escape(captured ? captured : "");
        free(captured);

        size_t jlen = (esc ? strlen(esc) : 2) + 32;
        char *json = (char *)malloc(jlen);
        if (json) {
            int n = snprintf(json, jlen, "{\"output\":%s}", esc ? esc : "\"\"");
            send_response(client, 200, "OK", "application/json; charset=utf-8", json, (size_t)n);
            free(json);
        }
        free(esc);
        return;
    }

    const char *not_found = "{\"error\":\"Not Found\"}";
    send_response(client, 404, "Not Found", "application/json", not_found, strlen(not_found));
}

int run_web_server(int port) {
    if (port <= 0) port = 8080;

#ifdef _WIN32
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        fprintf(stderr, "WSAStartup failed\n");
        return 1;
    }
#endif

    sock_t srv = socket(AF_INET, SOCK_STREAM, 0);
    if (srv == INVALID_SOCK) {
        fprintf(stderr, "Failed to create socket\n");
#ifdef _WIN32
        WSACleanup();
#endif
        return 1;
    }

    int opt = 1;
    setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, (const char *)&opt, sizeof(opt));

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons((unsigned short)port);

    if (bind(srv, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        fprintf(stderr, "Failed to bind port %d\n", port);
        close_sock(srv);
#ifdef _WIN32
        WSACleanup();
#endif
        return 1;
    }

    if (listen(srv, 16) < 0) {
        fprintf(stderr, "Listen failed\n");
        close_sock(srv);
#ifdef _WIN32
        WSACleanup();
#endif
        return 1;
    }

    printf("calc-pro web server running at http://127.0.0.1:%d  (Ctrl+C to stop)\n", port);
    fflush(stdout);

    for (;;) {
        struct sockaddr_in caddr;
#ifdef _WIN32
        int clen = sizeof(caddr);
#else
        socklen_t clen = sizeof(caddr);
#endif
        sock_t client = accept(srv, (struct sockaddr *)&caddr, &clen);
        if (client == INVALID_SOCK) continue;
        handle_client(client);
        close_sock(client);
    }

    close_sock(srv);
#ifdef _WIN32
    WSACleanup();
#endif
    return 0;
}
