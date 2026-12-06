#ifndef MINIOS_NET_HTTP_H
#define MINIOS_NET_HTTP_H
#include "types.h"

enum http_phase { HTTP_IDLE, HTTP_DNS, HTTP_ROUTE, HTTP_CONNECT, HTTP_RECEIVE, HTTP_DONE, HTTP_FAILED };
enum http_type { HTTP_TEXT, HTTP_HTML, HTTP_UNKNOWN, HTTP_OTHER };
struct http_result {
    enum http_phase phase;
    enum http_type type;
    unsigned status;
    size_t size;
    const char* error;
};

/* El llamador conserva body hasta que termine la petición o la cancele. */
const char* net_http_start(const char* host, uint16_t port, const char* path, uint8_t* body, size_t capacity);
const struct http_result* net_http_step(void);
void net_http_cancel(void);
void net_http_command(const char* args);
#endif
