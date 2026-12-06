#include "web_url.h"
#include "string.h"

static const char too_long[] = "Direccion demasiado larga";
static const char invalid[] = "Direccion invalida";
static const char protocol[] = "Protocolo de enlace no admitido";

static char lower(char c) { return c >= 'A' && c <= 'Z' ? c + 'a' - 'A' : c; }

static int prefix(const char* s, const char* name)
{
    while (*name) if (lower(*s++) != *name++) return 0;
    return 1;
}

static int format(struct web_url* url, char output[WEB_URL_SIZE])
{
    char number[6];
    size_t at = sizeof(number) - 1, h = strlen(url->host), p = strlen(url->path);
    number[at] = 0;
    unsigned port = url->port;
    if (port != (url->https ? 443u : 80u))
        while (port) { number[--at] = '0' + port % 10; port /= 10; }
    size_t n = sizeof(number) - at - 1, scheme = url->https ? 8 : 7;
    if (scheme + h + (n != 0) + n + p >= WEB_URL_SIZE) return 0;
    memcpy(output, url->https ? "https://" : "http://", scheme);
    memcpy(output + scheme, url->host, h);
    size_t used = scheme + h;
    if (n) {
        output[used++] = ':';
        memcpy(output + used, number + at, n);
        used += n;
    }
    memcpy(output + used, url->path, p + 1);
    return 1;
}

/* Conserva la consulta y normaliza los segmentos . y .. a partir de la raíz. */
static int clean_path(const char* path, char* output)
{
    size_t n = 0;
    while (path[n] && path[n] != '?' && path[n] != '#') ++n;
    size_t end = 1;
    output[0] = '/';
    for (size_t i = 0; i < n;) {
        if (path[i] == '/') { ++i; continue; }
        size_t begin = i;
        while (i < n && path[i] != '/') ++i;
        size_t length = i - begin;
        int dot = length == 1 && path[begin] == '.';
        int parent = length == 2 && !memcmp(path + begin, "..", 2);
        if (parent) {
            while (end > 1 && output[end - 1] != '/') --end;
            if (end > 1) --end;
        } else if (!dot) {
            if (end + (end > 1) + length >= WEB_URL_SIZE) return 0;
            if (end > 1) output[end++] = '/';
            memcpy(output + end, path + begin, length);
            end += length;
        }
        if (i == n && (dot || parent) && end > 1) {
            if (end >= WEB_URL_SIZE - 1) return 0;
            output[end++] = '/';
        }
    }
    if (n && path[n - 1] == '/' && end > 1 && output[end - 1] != '/') {
        if (end >= WEB_URL_SIZE - 1) return 0;
        output[end++] = '/';
    }
    while (path[n] && path[n] != '#') {
        if (end >= WEB_URL_SIZE - 1) return 0;
        output[end++] = path[n++];
    }
    output[end] = 0;
    return 1;
}

static const char* check_text(const char* text)
{
    if (strlen(text) >= WEB_URL_SIZE) return too_long;
    for (; *text; ++text)
        if ((unsigned char)*text < 33 || (unsigned char)*text > 126 || *text == '\\') return invalid;
    return 0;
}

const char* web_url_parse(const char* address, struct web_url* url)
{
    const char* error = check_text(address);
    if (error) return error;
    memset(url, 0, sizeof(*url));
    const char* p = address;
    if (prefix(p, "https://")) { url->https = 1; p += 8; }
    else if (prefix(p, "http://")) p += 7;
    size_t length = 0;
    while (*p && *p != ':' && *p != '/' && *p != '?' && *p != '#') {
        char c = lower(*p++);
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '-')) return invalid;
        url->host[length++] = c;
    }
    if (!length) return invalid;
    url->port = url->https ? 443 : 80;
    if (*p == ':') {
        ++p;
        if (p[0] == '/' && p[1] == '/') return protocol;
        if (*p < '0' || *p > '9') return invalid;
        unsigned port = 0;
        while (*p >= '0' && *p <= '9') {
            port = port * 10u + *p++ - '0';
            if (port > 65535) return invalid;
        }
        if (!port) return invalid;
        url->port = port;
    }
    if (*p && *p != '/' && *p != '?' && *p != '#') return invalid;
    return clean_path(p, url->path) ? 0 : too_long;
}

const char* web_url_resolve(const char* base, const char* reference, char output[WEB_URL_SIZE])
{
    const char* error = check_text(reference);
    if (error) return error;
    struct web_url url;
    if (!base || prefix(reference, "http://") || prefix(reference, "https://")) {
        error = web_url_parse(reference, &url);
    } else {
        error = web_url_parse(base, &url);
        if (error) return error;
        if (reference[0] == '/' && reference[1] == '/') {
            char absolute[WEB_URL_SIZE];
            size_t scheme = url.https ? 6 : 5, n = strlen(reference);
            if (scheme + n >= sizeof(absolute)) return too_long;
            memcpy(absolute, url.https ? "https:" : "http:", scheme);
            memcpy(absolute + scheme, reference, n + 1);
            error = web_url_parse(absolute, &url);
        } else if (*reference && *reference != '#') {
            for (size_t i = 0; reference[i] && reference[i] != '/' &&
                 reference[i] != '?' && reference[i] != '#'; ++i)
                if (reference[i] == ':') return protocol;
            char merged[WEB_URL_SIZE];
            size_t old = 0, slash = 0;
            for (; url.path[old] && url.path[old] != '?'; ++old)
                if (url.path[old] == '/') slash = old + 1;
            size_t prefix_length = reference[0] == '/' ? 0 : reference[0] == '?' ? old : slash;
            size_t n = strlen(reference);
            if (prefix_length + n >= sizeof(merged)) return too_long;
            memcpy(merged, url.path, prefix_length);
            memcpy(merged + prefix_length, reference, n + 1);
            if (!clean_path(merged, url.path)) return too_long;
        }
    }
    if (error) return error;
    return format(&url, output) ? 0 : too_long;
}
