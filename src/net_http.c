#include "net_http.h"
#include "net_dns.h"
#include "local_download.h"
#include "console.h"
#include "pit.h"
#include "ramfs.h"
#include "shell.h"
#include "string.h"

enum { TCP_HEADER = 20, TCP_FIN = 1, TCP_SYN = 2, TCP_RST = 4, TCP_PSH = 8, TCP_ACK = 16,
       TCP_WINDOW = 1024, REQUEST_MAX = 512, HEADER_MAX = 2048, RESPONSE_TIMEOUT = 600, MAX_TRANSFER_TIME = 1200 };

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
static struct http_request {
    struct http_result result;
    struct connection connection;
    struct net_arp_query route;
    struct dns_query dns;
    uint8_t* body;
    size_t capacity;
    char request[REQUEST_MAX];
    size_t request_size;
    uint8_t headers[HEADER_MAX];
    size_t header_size, expected;
    int got_headers, length_known;
    uint32_t first, sent, receive_started, received_at;
    unsigned attempts;
    int request_confirmed;
} job;

static void send_tcp(uint32_t seq, unsigned flags, const char* payload, size_t size)
{
    const struct connection* conn = &job.connection;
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

static int receive_tcp(struct segment* out)
{
    const struct connection* conn = &job.connection;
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

static int active(void)
{
    return job.result.phase >= HTTP_DNS && job.result.phase <= HTTP_RECEIVE;
}

static void finish(const char* error)
{
    job.result.phase = error ? HTTP_FAILED : HTTP_DONE;
    job.result.error = error;
    net_release();
}

void net_http_cancel(void)
{
    if (!active()) return;
    if (job.result.phase == HTTP_RECEIVE) send_tcp(job.connection.seq, TCP_RST | TCP_ACK, 0, 0);
    finish("Carga cancelada");
}

static void send_syn(void)
{
    send_tcp(job.connection.seq, TCP_SYN, 0, 0);
    job.sent = pit_ticks();
    ++job.attempts;
}

static void send_request(void)
{
    send_tcp(job.first, TCP_PSH | TCP_ACK, job.request, job.request_size);
    job.sent = pit_ticks();
}

static void step_connect(void)
{
    for (unsigned i = 0; i < 8; ++i) {
        struct segment incoming;
        if (!receive_tcp(&incoming) || incoming.ack != job.connection.seq + 1 ||
            !(incoming.flags & TCP_ACK)) continue;
        if (incoming.flags & TCP_RST) { finish("el servidor rechazo TCP"); return; }
        if (!(incoming.flags & TCP_SYN)) continue;
        job.first = ++job.connection.seq;
        job.connection.ack = incoming.seq + 1;
        send_tcp(job.first, TCP_ACK, 0, 0);
        send_request();
        job.connection.seq += job.request_size;
        job.receive_started = job.received_at = job.sent;
        job.result.phase = HTTP_RECEIVE;
        return;
    }
    if (pit_ticks() - job.sent >= NET_TIMEOUT) {
        if (job.attempts == 3) finish("tiempo de espera al conectar por TCP");
        else send_syn();
    }
}

static int header_prefix(const uint8_t* bytes, size_t size, const char* lower)
{
    if (size < strlen(lower)) return 0;
    for (size_t i = 0; lower[i]; ++i) {
        unsigned c = bytes[i];
        if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
        if (c != (unsigned char)lower[i]) return 0;
    }
    return 1;
}

static int mime(const uint8_t* bytes, size_t size, const char* expected)
{
    size_t prefix = strlen(expected);
    return header_prefix(bytes, size, expected) &&
           (prefix == size || bytes[prefix] == ';' || bytes[prefix] == ' ' || bytes[prefix] == '\t');
}

static const char* headers(void)
{
    const uint8_t* data = job.headers;
    size_t size = job.header_size;
    if (size < 16 || (!header_prefix(data, size, "http/1.0 ") &&
                       !header_prefix(data, size, "http/1.1 "))) return "cabecera HTTP invalida";
    for (size_t i = 9; i <= 11; ++i) {
        if (data[i] < '0' || data[i] > '9') return "estado HTTP invalido";
        job.result.status = job.result.status * 10 + data[i] - '0';
    }
    if (data[12] != ' ') return "estado HTTP invalido";
    if (job.result.status != 200) return "el servidor HTTP no devolvio 200";
    size_t position = 0;
    for (;;) {
        size_t end = position;
        while (end + 1 < size && (data[end] != '\r' || data[end + 1] != '\n')) end++;
        if (end + 1 >= size) return "linea HTTP invalida";
        if (position == end) return 0;
        size_t length = end - position;
        if (header_prefix(data + position, length, "transfer-encoding:"))
            return "Transfer-Encoding no admitido en este cliente HTTP";
        if (header_prefix(data + position, length, "content-length:")) {
            if (job.length_known) return "Content-Length duplicado";
            job.length_known = 1;
            size_t at = position + sizeof("content-length:") - 1;
            while (at < end && (data[at] == ' ' || data[at] == '\t')) at++;
            if (at == end || data[at] < '0' || data[at] > '9') return "Content-Length invalido";
            while (at < end && data[at] >= '0' && data[at] <= '9') {
                unsigned digit = data[at++] - '0';
                if (job.expected > job.capacity / 10 ||
                    (job.expected == job.capacity / 10 && digit > job.capacity % 10))
                    return "el archivo supera la capacidad";
                job.expected = job.expected * 10 + digit;
            }
            while (at < end && (data[at] == ' ' || data[at] == '\t')) at++;
            if (at != end) return "Content-Length invalido";
        }
        if (header_prefix(data + position, length, "content-type:")) {
            size_t at = position + sizeof("content-type:") - 1;
            while (at < end && (data[at] == ' ' || data[at] == '\t')) at++;
            job.result.type = mime(data + at, end - at, "text/html") ? HTTP_HTML :
                              mime(data + at, end - at, "text/plain") ? HTTP_TEXT : HTTP_OTHER;
        }
        if (header_prefix(data + position, length, "content-encoding:")) {
            size_t at = position + sizeof("content-encoding:") - 1;
            while (at < end && (data[at] == ' ' || data[at] == '\t')) at++;
            if (!mime(data + at, end - at, "identity")) return "respuesta HTTP comprimida no admitida";
        }
        position = end + 2;
    }
}

static const char* accept_body(const uint8_t* bytes, size_t size)
{
    while (size && !job.got_headers) {
        if (job.header_size == sizeof(job.headers)) return "cabecera HTTP demasiado larga";
        job.headers[job.header_size++] = *bytes++;
        --size;
        if (job.header_size < 4 || memcmp(job.headers + job.header_size - 4, "\r\n\r\n", 4)) continue;
        const char* error = headers();
        if (error) return error;
        job.got_headers = 1;
    }
    if (size > job.capacity - job.result.size) return "el archivo supera la capacidad";
    if (job.length_known && size > job.expected - job.result.size) return "el cuerpo excede Content-Length";
    if (size) memcpy(job.body + job.result.size, bytes, size);
    job.result.size += size;
    return 0;
}

static void step_response(void)
{
    struct connection* conn = &job.connection;
    for (unsigned i = 0; i < 8; ++i) {
        struct segment incoming;
        if (!receive_tcp(&incoming) || !(incoming.flags & TCP_ACK)) continue;
        if (incoming.ack != conn->seq) {
            /* Si se perdió el ACK al SYN-ACK, confirmarlo otra vez. */
            if ((incoming.flags & TCP_SYN) && incoming.ack == job.first)
                send_tcp(job.first, TCP_ACK, 0, 0);
            continue;
        }
        if (incoming.flags & TCP_RST) { finish("el servidor cerro la conexion TCP"); return; }
        job.request_confirmed = 1;
        unsigned fin = incoming.flags & TCP_FIN;
        if (!(incoming.flags & TCP_SYN) && incoming.seq == conn->ack && (incoming.size || fin)) {
            const char* error = accept_body(incoming.body, incoming.size);
            conn->ack += incoming.size + (fin != 0);
            job.received_at = pit_ticks();
            int complete = job.got_headers && (job.length_known ? job.result.size == job.expected : fin != 0);
            if (error || complete || fin) {
                send_tcp(conn->seq, TCP_FIN | TCP_ACK, 0, 0);
                finish(error ? error : complete ? 0 : "descarga HTTP truncada");
                return;
            }
        }
        if (incoming.size || (incoming.flags & (TCP_FIN | TCP_SYN)))
            send_tcp(conn->seq, TCP_ACK, 0, 0);
    }
    uint32_t now = pit_ticks();
    if (now - job.received_at >= RESPONSE_TIMEOUT || now - job.receive_started >= MAX_TRANSFER_TIME) {
        send_tcp(conn->seq, TCP_RST | TCP_ACK, 0, 0);
        finish(job.got_headers && job.result.size ? "descarga HTTP truncada" : "tiempo de espera HTTP agotado");
    } else if (!job.request_confirmed && now - job.sent >= NET_TIMEOUT) send_request();
}

const struct http_result* net_http_step(void)
{
    if (job.result.phase == HTTP_DNS) {
        uint8_t ip[4];
        enum net_step result = dns_step(&job.dns, ip);
        if (result == NET_FAILED) finish(job.dns.error);
        else if (result == NET_DONE) {
            net_route_begin(&job.route, ip);
            job.result.phase = HTTP_ROUTE;
        }
    } else if (job.result.phase == HTTP_ROUTE) {
        enum net_step result = net_route_step(&job.route);
        if (result == NET_FAILED) finish("el siguiente salto no responde a ARP");
        else if (result == NET_DONE) {
            struct connection* conn = &job.connection;
            conn->peer = job.route.peer;
            conn->local = net_port();
            uint32_t lo, hi;
            __asm__ volatile ("rdtsc" : "=a"(lo), "=d"(hi));
            conn->seq = lo ^ hi ^ ((uint32_t)conn->local << 16);
            job.result.phase = HTTP_CONNECT;
            send_syn();
        }
    } else if (job.result.phase == HTTP_CONNECT) step_connect();
    else if (job.result.phase == HTTP_RECEIVE) step_response();
    return &job.result;
}

static int http_token(const char* text)
{
    if (!*text) return 0;
    for (; *text; ++text)
        if ((unsigned char)*text < 33 || (unsigned char)*text > 126) return 0;
    return 1;
}

const char* net_http_start(const char* host, uint16_t port, const char* path, uint8_t* body, size_t capacity)
{
    if (!port || path[0] != '/' || !http_token(path) || !http_token(host)) return "puerto o ruta HTTP invalidos";
    char port_text[6];
    unsigned n = sizeof(port_text) - 1;
    port_text[n] = 0;
    for (unsigned value = port; value; value /= 10) port_text[--n] = '0' + value % 10;
    const char* parts[] = {"GET ", path, " HTTP/1.0\r\nHost: ", host, ":", port_text + n,
                           "\r\nConnection: close\r\nAccept-Encoding: identity\r\n\r\n"};
    char request[REQUEST_MAX];
    size_t at = 0;
    for (unsigned i = 0; i < sizeof(parts) / sizeof(parts[0]); ++i) {
        size_t size = strlen(parts[i]);
        if (size > sizeof(request) - at) return "solicitud HTTP demasiado larga";
        memcpy(request + at, parts[i], size);
        at += size;
    }

    const char* error = net_acquire();
    if (error) return error;
    memset(&job, 0, sizeof(job));
    job.result.type = HTTP_UNKNOWN;
    job.body = body;
    job.capacity = capacity;
    job.connection.remote = port;
    job.request_size = at;
    memcpy(job.request, request, at);
    uint8_t ip[4];
    if (dns_ipv4_literal(host, ip)) {
        net_route_begin(&job.route, ip);
        job.result.phase = HTTP_ROUTE;
    } else {
        job.result.phase = HTTP_DNS;
        if (!dns_begin(&job.dns, host)) {
            finish(job.dns.error);
            return job.result.error;
        }
    }
    return 0;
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

void net_http_command(const char* args)
{
    char host[64], port[6], path[SHELL_MAX_LINE], file[RAMFS_NAME_MAX + 1];
    if (!arg(&args, host, sizeof(host)) || !arg(&args, port, sizeof(port)) ||
        !arg(&args, path, sizeof(path)) || !arg(&args, file, sizeof(file)) || *args) {
        console_line("Uso: httpget host puerto /ruta nombre.txt");
        return;
    }
    const char* error = download_destination(file);
    uint8_t body[RAMFS_DATA_MAX];
    if (!error) error = net_http_start(host, number_port(port), path, body, ramfs_data_limit());
    if (!error) {
        const struct http_result* reply;
        do {
            reply = net_http_step();
            if (reply->phase == HTTP_DONE || reply->phase == HTTP_FAILED) break;
            __asm__ volatile ("hlt");
        } while (1);
        error = reply->error ? reply->error : download_save(file, body, reply->size);
    }
    if (error) { console_write("ERROR: "); console_line(error); return; }
    console_write("Descarga HTTP guardada: "); console_line(file);
}
