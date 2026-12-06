#ifndef MINIOS_WEB_DOCUMENT_H
#define MINIOS_WEB_DOCUMENT_H
#include "web_url.h"

#define WEB_BODY_SIZE 8192
#define WEB_LINK_COUNT 16
#define WEB_HEADING 128

struct web_document {
    char title[64], text[WEB_BODY_SIZE + 1];
    uint8_t mark[WEB_BODY_SIZE];
    char links[WEB_LINK_COUNT][WEB_URL_SIZE];
    size_t size;
    unsigned link_count;
    int truncated;
};

void web_document_parse(struct web_document* doc, const uint8_t* bytes, size_t size, int html);
#endif
