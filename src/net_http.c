#include "net_http.h"
#include "net_dns.h"
#include "local_download.h"
#include "console.h"
#include "pit.h"
#include "ramfs.h"
#include "shell.h"
#include "string.h"

enum { TCP_HEADER = 20, TCP_FIN = 1, TCP_SYN = 2, TCP_RST = 4, TCP_PSH = 8, TCP_ACK = 16,
       TCP_WINDOW = 1024, REQUEST_MAX = 384, HEADER_MAX = 1536, RESPONSE_TIMEOUT = 600 };

struct connection {
    struct net_peer peer;
    uint16_t local, remote;
    uint32_t seq, ack;
};
struct segment {
    uint32_t seq, ack;
    unsigned flags;
    const uint8_t* body;
    size_t size;
};
struct response {
    uint8_t data[HEADER_MAX + RAMFS_DATA_MAX];
    size_t size, header, body;
};

static void send_tcp(const struct connection* conn, uint32_t seq, unsigned flags,
                     const char* payload, size_t size)
{
    uint8_t packet[TCP_HEADER + REQUEST_MAX] = {0};
    net_write16(packet, conn->local);
    net_write16(packet + 2, conn->remote);
    net_write32(packet + 4, seq);
    net_write32(packet + 8, conn->ack);
    packet[12] = TCP_HEADER / 4u << 4;
    packet[13] = flags;
    net_write16(packet + 14, TCP_WINDOW);
    if (size) memcpy(packet + TCP_HEADER, payload, size);
    net_write16(packet + 16, net_checksum(NET_TCP, net_address, conn->peer.ip, packet, TCP_HEADER + size));
    net_send(&conn->peer, NET_TCP, packet, TCP_HEADER + size);
}

static int receive_tcp(const struct connection* conn, struct segment* out)
{
    const uint8_t* packet;
    size_t total = net_receive(&conn->peer, NET_TCP, &packet);
    if (total < TCP_HEADER || net_read16(packet) != conn->remote ||
        net_read16(packet + 2) != conn->local) return 0;
    size_t header = (packet[12] >> 4) * 4u;
    if (header < TCP_HEADER || header > total ||
        net_checksum(NET_TCP, conn->peer.ip, net_address, packet, total)) return 0;
    *out = (struct segment){net_read32(packet + 4), net_read32(packet + 8), packet[13],
                           packet + header, total - header};
    return 1;
}

static const char* connect_tcp(struct connection* conn)
{
    uint32_t lo, hi;
    __asm__ volatile ("rdtsc" : "=a"(lo), "=d"(hi));
    conn->seq = lo ^ hi ^ ((uint32_t)conn->local << 16);
    for (unsigned attempt = 0; attempt < 3; ++attempt) {
        send_tcp(conn, conn->seq, TCP_SYN, 0, 0);
        uint32_t start = pit_ticks();
        do {
            struct segment incoming;
            if (receive_tcp(conn, &incoming) && incoming.ack == conn->seq + 1 &&
                (incoming.flags & TCP_ACK)) {
                if (incoming.flags & TCP_RST) return "el servidor rechazo TCP";
                if (incoming.flags & TCP_SYN) {
                    conn->seq++;
                    conn->ack = incoming.seq + 1;
                    send_tcp(conn, conn->seq, TCP_ACK, 0, 0);
                    return 0;
                }
            }
            __asm__ volatile ("hlt");
        } while (pit_ticks() - start < NET_TIMEOUT);
    }
    return "tiempo de espera al conectar por TCP";
}

static int header_name(const uint8_t* bytes, size_t size, const char* name)
{
    if (size < strlen(name)) return 0;
    for (size_t i = 0; name[i]; ++i) {
        unsigned c = bytes[i];
        if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
        if (c != (unsigned char)name[i]) return 0;
    }
    return 1;
}

static const char* read_headers(struct response* resp)
{
    const uint8_t* data = resp->data;
    size_t size = resp->size;
    if (size < 16 || (!header_name(data, size, "http/1.0 ") &&
                       !header_name(data, size, "http/1.1 "))) return "cabecera HTTP invalida";
    if (memcmp(data + 9, "200 ", 4)) return "el servidor HTTP no devolvio 200";
    size_t position = 0;
    int length_seen = 0;
    for (;;) {
        size_t end = position;
        while (end + 1 < resp->header && (data[end] != '\r' || data[end + 1] != '\n')) end++;
        if (end + 1 >= resp->header) return "linea HTTP invalida";
        if (position == end) break;
        size_t length = end - position;
        if (header_name(data + position, length, "transfer-encoding:"))
            return "se requiere HTTP con Content-Length";
        if (header_name(data + position, length, "content-length:")) {
            if (length_seen++) return "Content-Length duplicado";
            size_t at = position + sizeof("content-length:") - 1;
            while (at < end && (data[at] == ' ' || data[at] == '\t')) at++;
            if (at == end || data[at] < '0' || data[at] > '9') return "Content-Length invalido";
            while (at < end && data[at] >= '0' && data[at] <= '9') {
                resp->body = resp->body * 10 + data[at++] - '0';
                if (resp->body > ramfs_data_limit()) return "el archivo supera la capacidad";
            }
            while (at < end && (data[at] == ' ' || data[at] == '\t')) at++;
            if (at != end) return "Content-Length invalido";
        }
        position = end + 2;
    }
    return length_seen ? 0 : "falta Content-Length";
}

static const char* accept_body(struct response* resp, const uint8_t* bytes, size_t size)
{
    if (size > sizeof(resp->data) - resp->size) return "respuesta HTTP demasiado grande";
    size_t old = resp->size;
    memcpy(resp->data + old, bytes, size);
    resp->size += size;
    if (!resp->header) {
        for (size_t i = old > 3 ? old - 3 : 0; i + 4 <= resp->size; ++i) {
            if (memcmp(resp->data + i, "\r\n\r\n", 4)) continue;
            resp->header = i + 4;
            if (resp->header > HEADER_MAX) return "cabecera HTTP demasiado larga";
            const char* error = read_headers(resp);
            if (error) return error;
            break;
        }
        if (!resp->header && resp->size >= HEADER_MAX) return "cabecera HTTP demasiado larga";
    }
    return resp->header && resp->size - resp->header > resp->body ?
            "el cuerpo excede Content-Length" : 0;
}

static const char* request_http(struct connection* conn, const char* request, struct response* response)
{
    const char* error = connect_tcp(conn);
    if (error) return error;
    size_t size = strlen(request);
    uint32_t start = pit_ticks(), sent = start;
    uint32_t first = conn->seq;
    int confirmed = 0;
    send_tcp(conn, first, TCP_PSH | TCP_ACK, request, size);
    conn->seq += size;
    do {
        struct segment incoming;
        if (receive_tcp(conn, &incoming) && (incoming.flags & TCP_ACK)) {
            if (incoming.flags & TCP_RST) return "el servidor cerro la conexion TCP";
            if (incoming.ack == conn->seq) confirmed = 1;
            if (!(incoming.flags & TCP_SYN) && incoming.seq == conn->ack) {
                error = accept_body(response, incoming.body, incoming.size);
                conn->ack += incoming.size;
                if (incoming.flags & TCP_FIN) conn->ack++;
                int complete = response->header && response->size - response->header == response->body;
                if (error || complete || (incoming.flags & TCP_FIN)) {
                    send_tcp(conn, conn->seq, TCP_FIN | TCP_ACK, 0, 0);
                    if (error) return error;
                    return complete ? 0 : "descarga HTTP truncada";
                }
            }
            if (incoming.size || (incoming.flags & (TCP_FIN | TCP_SYN)))
                send_tcp(conn, conn->seq, TCP_ACK, 0, 0);
        }
        uint32_t now = pit_ticks();
        if (!confirmed && now - sent >= NET_TIMEOUT) {
            send_tcp(conn, first, TCP_PSH | TCP_ACK, request, size);
            sent = now;
        }
        __asm__ volatile ("hlt");
    } while (pit_ticks() - start < RESPONSE_TIMEOUT);
    send_tcp(conn, conn->seq, TCP_RST | TCP_ACK, 0, 0);
    return "tiempo de espera HTTP agotado";
}

static int arg(const char** cursor, char* buffer, size_t capacity)
{
    size_t n = 0;
    while (**cursor == ' ' || **cursor == '\t') (*cursor)++;
    while (**cursor && **cursor != ' ' && **cursor != '\t') {
        unsigned char c = **cursor;
        if (n + 1 >= capacity || c < 33 || c > 126) return 0;
        buffer[n++] = c;
        (*cursor)++;
    }
    buffer[n] = 0;
    while (**cursor == ' ' || **cursor == '\t') (*cursor)++;
    return n != 0;
}

static uint16_t number_port(const char* text)
{
    unsigned n = 0;
    while (*text >= '0' && *text <= '9') {
        n = n * 10 + *text++ - '0';
        if (n > 65535) return 0;
    }
    return *text ? 0 : (uint16_t)n;
}

static const char* httpget(const char* host, const char* port, const char* path, const char* file)
{
    const char* error = download_destination(file);
    if (error) return error;
    struct connection conn = {0};
    conn.remote = number_port(port);
    if (!conn.remote || path[0] != '/') return "puerto o ruta HTTP invalidos";
    if (!net_start()) return "NE2000 PCI no disponible";
    uint8_t ip[4];
    if (!dns_ipv4_literal(host, ip)) {
        error = dns_resolve(host, ip);
        if (error) return error;
    }
    if (!net_route(ip, &conn.peer)) return "el siguiente salto no responde a ARP";
    conn.local = net_port();

    char request[REQUEST_MAX];
    /* El máximo de la línea de shell deja espacio para las cabeceras fijas. */
    const char* parts[] = {"GET ", path, " HTTP/1.0\r\nHost: ", host, ":", port,
                           "\r\nConnection: close\r\n\r\n"};
    size_t at = 0;
    for (unsigned i = 0; i < sizeof(parts) / sizeof(parts[0]); ++i) {
        size_t n = strlen(parts[i]);
        if (n >= sizeof(request) - at) return "solicitud HTTP demasiado larga";
        memcpy(request + at, parts[i], n);
        at += n;
    }
    request[at] = 0;
    struct response response = {0};
    error = request_http(&conn, request, &response);
    return error ? error : download_save(file, response.data + response.header, response.body);
}

void net_http_command(const char* args)
{
    char host[64], port[6], path[SHELL_MAX_LINE], file[RAMFS_NAME_MAX + 1];
    if (!arg(&args, host, sizeof(host)) || !arg(&args, port, sizeof(port)) ||
        !arg(&args, path, sizeof(path)) || !arg(&args, file, sizeof(file)) || *args) {
        console_line("Uso: httpget host puerto /ruta nombre.txt");
        return;
    }
    const char* error = httpget(host, port, path, file);
    if (error) { console_write("ERROR: "); console_line(error); return; }
    console_write("Descarga HTTP guardada: "); console_line(file);
}
