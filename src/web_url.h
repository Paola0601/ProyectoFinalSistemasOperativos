#ifndef MINIOS_WEB_URL_H
#define MINIOS_WEB_URL_H
#include "types.h"

#define WEB_URL_SIZE 192
struct web_url {
    char host[WEB_URL_SIZE], path[WEB_URL_SIZE];
    uint16_t port;
    int https;
};

const char* web_url_parse(const char* address, struct web_url* url);
const char* web_url_resolve(const char* base, const char* reference, char output[WEB_URL_SIZE]);
#endif
