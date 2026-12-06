#include "web_document.h"
#include "string.h"

struct span { const uint8_t* data; size_t size; };
struct parser {
    struct web_document* doc;
    unsigned link;
    int heading, pre, title, hidden;
    struct span skip;
};

static unsigned lower(unsigned c) { return c >= 'A' && c <= 'Z' ? c + 'a' - 'A' : c; }
static int whitespace(unsigned c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

static int same(struct span value, const char* name)
{
    if (value.size != strlen(name)) return 0;
    for (size_t i = 0; i < value.size; ++i)
        if (lower(value.data[i]) != (unsigned char)name[i]) return 0;
    return 1;
}

static int prefix(struct span value, const char* c)
{
    size_t size = strlen(c);
    return size <= value.size && !memcmp(value.data, c, size);
}

static void emit(struct web_document* doc, unsigned c, unsigned style)
{
    if (doc->size == WEB_BODY_SIZE) { doc->truncated = 1; return; }
    doc->text[doc->size] = c == '\n' || (c >= 32 && c <= 126) ? c : '?';
    doc->mark[doc->size++] = style;
    doc->text[doc->size] = 0;
}

static unsigned entity(struct span text, size_t* used)
{
    *used = 1;
    if (!text.size || text.data[0] != '&') return text.size ? text.data[0] : 0;
    size_t end = 1;
    while (end < text.size && end < 12 && text.data[end] != ';' &&
           !whitespace(text.data[end]) && text.data[end] != '<') ++end;
    if (end == text.size || text.data[end] != ';') return '&';
    struct span name = {text.data + 1, end - 1};
    unsigned c = 0;
    if (same(name, "amp")) c = '&';
    else if (same(name, "lt")) c = '<';
    else if (same(name, "gt")) c = '>';
    else if (same(name, "quot")) c = '"';
    else if (same(name, "apos")) c = '\'';
    else if (same(name, "nbsp")) c = ' ';
    else if (name.size > 1 && name.data[0] == '#') {
        unsigned radix = 10;
        size_t i = 1;
        if (lower(name.data[i]) == 'x') { radix = 16; ++i; }
        if (i == name.size) return '&';
        for (; i < name.size; ++i) {
            unsigned d = lower(name.data[i]);
            if (d >= '0' && d <= '9') d -= '0';
            else if (d >= 'a' && d <= 'f') d = d - 'a' + 10;
            else return '&';
            if (d >= radix || c > 0x10ffffu / radix || c * radix + d > 0x10ffffu) return '&';
            c = c * radix + d;
        }
    } else return '&';
    *used = end + 1;
    return c >= 32 && c <= 126 ? c : '?';
}

static void line_break(struct web_document* doc, unsigned count)
{
    if (!doc->size) return;
    while (doc->size && doc->text[doc->size - 1] == ' ') --doc->size;
    doc->text[doc->size] = 0;
    if (!doc->size) return;
    unsigned already = 0;
    for (size_t i = doc->size; i && already < count && doc->text[i - 1] == '\n'; --i) ++already;
    while (already++ < count) emit(doc, '\n', 0);
}

static struct span href(struct span attrs)
{
    size_t i = 0;
    while (i < attrs.size) {
        while (i < attrs.size && whitespace(attrs.data[i])) ++i;
        size_t start = i;
        while (i < attrs.size && !whitespace(attrs.data[i]) && attrs.data[i] != '=') ++i;
        struct span name = {attrs.data + start, i - start};
        while (i < attrs.size && whitespace(attrs.data[i])) ++i;
        if (i == attrs.size) return (struct span){0};
        if (attrs.data[i] != '=') continue;
        ++i;
        while (i < attrs.size && whitespace(attrs.data[i])) ++i;
        unsigned quote = i < attrs.size ? attrs.data[i] : 0;
        int quoted = quote == '"' || quote == '\'';
        if (quoted) ++i;
        start = i;
        while (i < attrs.size && (quoted ? attrs.data[i] != quote : !whitespace(attrs.data[i]))) ++i;
        struct span value = {attrs.data + start, i - start};
        if (quoted && i < attrs.size) ++i;
        if (same(name, "href")) return value;
    }
    return (struct span){0};
}

static unsigned add_link(struct web_document* doc, struct span value)
{
    if (!value.size) return 0;
    if (doc->link_count == WEB_LINK_COUNT || value.size >= WEB_URL_SIZE) {
        doc->truncated = 1;
        return 0;
    }
    char* output = doc->links[doc->link_count];
    size_t at = 0;
    for (size_t i = 0; i < value.size;) {
        size_t used;
        unsigned c = entity((struct span){value.data + i, value.size - i}, &used);
        output[at++] = c;
        i += used;
    }
    output[at] = 0;
    return ++doc->link_count;
}

static void handle_tag(struct parser* p, struct span tag, struct span attrs, int closing)
{
    if (p->skip.size) {
        if (closing && tag.size == p->skip.size) {
            size_t i = 0;
            while (i < tag.size && lower(tag.data[i]) == lower(p->skip.data[i])) ++i;
            if (i == tag.size) p->skip = (struct span){0};
        }
        return;
    }
    if (same(tag, "script") || same(tag, "style") || same(tag, "template")) {
        if (!closing) p->skip = tag;
        return;
    }
    if (same(tag, "head")) { p->hidden = !closing; return; }
    if (same(tag, "title")) { p->title = !closing; return; }
    if (p->hidden) return;
    if (tag.size == 2 && lower(tag.data[0]) == 'h' && tag.data[1] >= '1' && tag.data[1] <= '6') {
        line_break(p->doc, closing ? 1 : 2);
        p->heading = !closing;
    } else if (same(tag, "br")) {
        if (!closing) line_break(p->doc, 1);
    } else if (same(tag, "li")) {
        line_break(p->doc, 1);
        if (!closing) { emit(p->doc, '-', 0); emit(p->doc, ' ', 0); }
    } else if (same(tag, "p") || same(tag, "div") || same(tag, "ul") ||
               same(tag, "ol") || same(tag, "section") || same(tag, "pre")) {
        line_break(p->doc, 2);
        if (same(tag, "pre")) p->pre = !closing;
    } else if (same(tag, "a")) p->link = closing ? 0 : add_link(p->doc, href(attrs));
}

static size_t parse_tag(struct parser* p, struct span input)
{
    if (prefix(input, "<!--")) {
        for (size_t i = 4; i + 3 <= input.size; ++i)
            if (!memcmp(input.data + i, "-->", 3)) return i + 3;
        return input.size;
    }
    size_t i = 1;
    int closing = i < input.size && input.data[i] == '/';
    if (closing) ++i;
    size_t name = i;
    for (; i < input.size; ++i) {
        unsigned c = lower(input.data[i]);
        if (!(c >= 'a' && c <= 'z') && !(c >= '0' && c <= '9')) break;
    }
    struct span tag = {input.data + name, i - name};
    if (!tag.size && (i == input.size || (input.data[i] != '!' && input.data[i] != '?'))) return 0;
    size_t start = i;
    unsigned quote = 0;
    for (; i < input.size; ++i) {
        unsigned c = input.data[i];
        if (quote) { if (c == quote) quote = 0; }
        else if (c == '\'' || c == '"') quote = c;
        else if (c == '>') {
            if (tag.size) handle_tag(p, tag, (struct span){input.data + start, i - start}, closing);
            return i + 1;
        }
    }
    return input.size;
}

void web_document_parse(struct web_document* doc, const uint8_t* bytes, size_t size, int html)
{
    memset(doc, 0, sizeof(*doc));
    struct parser p = {.doc = doc};
    size_t title = 0;
    for (size_t i = 0; i < size;) {
        struct span input = {bytes + i, size - i};
        if (html && bytes[i] == '<') {
            size_t used = parse_tag(&p, input);
            if (used) { i += used; continue; }
        }
        size_t used = 1;
        unsigned c = html ? entity(input, &used) : bytes[i];
        i += used;
        if (p.skip.size) continue;
        if (p.title) {
            if (title + 1 < sizeof(doc->title))
                doc->title[title++] = whitespace(c) ? ' ' : c >= 32 && c <= 126 ? c : '?';
            continue;
        }
        if (p.hidden) continue;
        if (!html || p.pre) {
            if (c != '\r') emit(doc, c == '\t' ? ' ' : c, p.link);
            continue;
        }
        if (whitespace(c)) {
            if (!doc->size || doc->text[doc->size - 1] == ' ' || doc->text[doc->size - 1] == '\n') continue;
            c = ' ';
        }
        emit(doc, c, p.link | (p.heading ? WEB_HEADING : 0));
    }
}
