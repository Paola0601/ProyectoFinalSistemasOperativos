#include "net_dns.h"
#include "console.h"
#include "pit.h"
#include "string.h"

enum { DNS_HEADER = 12, DNS_A = 1, DNS_CNAME = 5, DNS_IN = 1, DNS_PORT = 53 };

int dns_ipv4_literal(const char* text, uint8_t ip[4])
{
    for (unsigned i = 0; i < 4; ++i) {
        unsigned value = 0, digits = 0;
        while (*text >= '0' && *text <= '9') {
            value = value * 10 + (*text++ - '0');
            if (++digits > 3 || value > 255) return 0;
        }
        if (!digits || *text != (i == 3 ? 0 : '.')) return 0;
        ip[i] = value;
        if (i < 3) ++text;
    }
    return 1;
}

static char lower(char c) { return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c; }

static int encode_name(const char* name, uint8_t* wire, char* expected)
{
    size_t length = strlen(name);
    if (!length || length > DNS_NAME_MAX) return 0;
    uint8_t* start = wire;
    size_t offset = 0;
    while (offset < length) {
        size_t first = offset;
        while (name[offset] && name[offset] != '.') {
            char c = lower(name[offset]);
            if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
                  (c == '-' && offset != first))) return 0;
            expected[offset++] = c;
        }
        size_t n = offset - first;
        if (!n || n > 63 || name[offset - 1] == '-') return 0;
        *wire++ = n;
        memcpy(wire, expected + first, n);
        wire += n;
        if (offset == length) break;
        if (offset + 1 == length) return 0;
        expected[offset++] = '.';
    }
    expected[length] = 0;
    *wire++ = 0;
    return wire - start;
}

/* Consume el nombre comprimido y devuelve el desplazamiento siguiente
 * en el lugar original, incluso si encontró un puntero. */
static int decode_name(const uint8_t* data, size_t size, size_t* offset, char* output)
{
    size_t at = *offset, n = 0;
    int jumped = 0;
    for (unsigned hop = 0; hop < 128 && at < size; ++hop) {
        unsigned label = data[at++];
        if (!label) {
            if (!jumped) *offset = at;
            output[n] = 0;
            return 1;
        }
        if ((label & 0xc0u) == 0xc0u) {
            if (at >= size) return 0;
            unsigned next = ((label & 63u) << 8) | data[at++];
            if (next >= at - 2) return 0;
            if (!jumped) *offset = at;
            at = next;
            jumped = 1;
            continue;
        }
        if (label > 63 || label > size - at || n + (n != 0) + label > DNS_NAME_MAX) return 0;
        if (n) output[n++] = '.';
        while (label--) {
            char c = lower((char)data[at++]);
            if (!c || c == '.') return 0;
            output[n++] = c;
        }
    }
    return 0;
}

static const char* parse_reply(const uint8_t* wire, size_t length, char* wanted, uint8_t ip[4])
{
    unsigned flags = net_read16(wire + 2);
    if ((flags & 0xf800u) != 0x8000u || net_read16(wire + 4) != 1) return "respuesta DNS invalida";
    if (flags & 0x0200u) return "respuesta DNS truncada";
    unsigned count = net_read16(wire + 6);
    char owner[DNS_NAME_MAX + 1];
    size_t records = DNS_HEADER;
    if (!decode_name(wire, length, &records, owner) || strcmp(owner, wanted) ||
        length - records < 4 || net_read16(wire + records) != DNS_A ||
        net_read16(wire + records + 2) != DNS_IN) return "pregunta DNS diferente";
    if ((flags & 15u) == 3) return "nombre DNS inexistente";
    if (flags & 15u) return "el servidor DNS rechazo la consulta";
    records += 4;

    for (unsigned depth = 0; depth < 8; ++depth) {
        int found_alias = 0;
        size_t at = records;
        for (unsigned n = 0; n < count; ++n) {
            if (!decode_name(wire, length, &at, owner) || length - at < 10) return "respuesta DNS invalida";
            unsigned type = net_read16(wire + at), cls = net_read16(wire + at + 2);
            unsigned bytes = net_read16(wire + at + 8);
            at += 10;
            if (bytes > length - at) return "respuesta DNS incompleta";
            if (cls == DNS_IN && !strcmp(owner, wanted)) {
                if (type == DNS_A && bytes == 4) {
                    memcpy(ip, wire + at, 4);
                    return 0;
                }
                if (type == DNS_CNAME) {
                    size_t alias = at;
                    if (!decode_name(wire, length, &alias, wanted) || alias != at + bytes)
                        return "alias DNS invalido";
                    found_alias = 1;
                    break;
                }
            }
            at += bytes;
        }
        if (!found_alias) return "DNS sin direccion IPv4";
    }
    return "cadena de alias DNS demasiado larga";
}

int dns_begin(struct dns_query* query, const char* name)
{
    memset(query, 0, sizeof(*query));
    int name_bytes = encode_name(name, query->wire + DNS_HEADER, query->name);
    if (!name_bytes) { query->error = "nombre DNS invalido"; return 0; }
    query->port = net_port();
    query->id = (uint16_t)pit_ticks() ^ query->port;
    net_write16(query->wire, query->id);
    net_write16(query->wire + 2, 0x0100);
    net_write16(query->wire + 4, 1);
    net_write16(query->wire + DNS_HEADER + name_bytes, DNS_A);
    net_write16(query->wire + DNS_HEADER + name_bytes + 2, DNS_IN);
    query->size = DNS_HEADER + name_bytes + 4;
    net_route_begin(&query->route, net_nameserver);
    return 1;
}

static void dns_send(struct dns_query* query)
{
    net_send_udp(&query->route.peer, query->port, DNS_PORT, query->wire, query->size);
    ++query->attempts;
    query->sent = pit_ticks();
}

enum net_step dns_step(struct dns_query* query, uint8_t ip[4])
{
    if (query->error) return NET_FAILED;
    if (!query->attempts) {
        enum net_step arp = net_route_step(&query->route);
        if (arp == NET_WAIT) return NET_WAIT;
        if (arp == NET_FAILED) {
            query->error = "el DNS no responde a ARP";
            return NET_FAILED;
        }
        dns_send(query);
        return NET_WAIT;
    }
    for (unsigned i = 0; i < 8; ++i) {
        uint16_t from;
        const uint8_t* reply;
        size_t size = net_receive_udp(&query->route.peer, query->port, &from, &reply);
        if (size >= DNS_HEADER && from == DNS_PORT && net_read16(reply) == query->id) {
            query->error = parse_reply(reply, size, query->name, ip);
            return query->error ? NET_FAILED : NET_DONE;
        }
    }
    if (pit_ticks() - query->sent >= NET_TIMEOUT) {
        if (query->attempts == 2) {
            query->error = "tiempo de espera DNS agotado";
            return NET_FAILED;
        }
        dns_send(query);
    }
    return NET_WAIT;
}

void net_resolve_command(const char* name)
{
    if (!*name) { console_line("Uso: resolve dominio"); return; }
    const char* error = net_acquire();
    if (error) { console_write("ERROR: "); console_line(error); return; }
    uint8_t ip[4];
    struct dns_query query;
    if (dns_begin(&query, name))
        while (dns_step(&query, ip) == NET_WAIT) __asm__ volatile ("hlt");
    error = query.error;
    net_release();
    if (error) { console_write("ERROR: "); console_line(error); return; }
    console_write(name); console_write(" -> "); net_print_ip(ip); console_putc('\n');
}
