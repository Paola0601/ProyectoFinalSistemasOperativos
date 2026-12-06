#include "net.h"
#include "console.h"
#include "ne2k.h"
#include "pit.h"
#include "string.h"

enum { ETH = 14, IP = 20, UDP = 8, ARP = 28, ETH_IPV4 = 0x0800, ETH_ARP = 0x0806 };
const uint8_t net_address[4] = {10, 0, 2, 15};
const uint8_t net_gateway[4] = {10, 0, 2, 2};
const uint8_t net_nameserver[4] = {10, 0, 2, 3};
static const uint8_t broadcast[] = {255, 255, 255, 255, 255, 255};
static uint8_t mac[6], frame[ETHERNET_MAX_FRAME];
static uint16_t next_port = 49151, identification;
static int acquired;

uint16_t net_read16(const uint8_t* p) { return ((uint16_t)p[0] << 8) | p[1]; }
uint32_t net_read32(const uint8_t* p) { return ((uint32_t)net_read16(p) << 16) | net_read16(p + 2); }
void net_write16(uint8_t* p, uint16_t value) { p[0] = value >> 8; p[1] = value; }
void net_write32(uint8_t* p, uint32_t value)
{
    net_write16(p, value >> 16);
    net_write16(p + 2, value);
}

static unsigned add(unsigned sum, const uint8_t* data, size_t size)
{
    while (size >= 2) { sum += net_read16(data); data += 2; size -= 2; }
    if (size) sum += (unsigned)*data << 8;
    return sum;
}

static uint16_t fold(unsigned sum)
{
    while (sum >> 16) sum = (sum & 0xffffu) + (sum >> 16);
    return (uint16_t)~sum;
}

uint16_t net_checksum(uint8_t protocol, const uint8_t source[4], const uint8_t destination[4],
                     const uint8_t* data, size_t size)
{
    return fold(add(add(add(protocol + size, source, 4), destination, 4), data, size));
}

const char* net_acquire(void)
{
    if (acquired) return "Red ocupada con otra operacion";
    if (!ne2k_init(mac)) return "NE2000 PCI no disponible. Usa make run-net.";
    acquired = 1;
    return 0;
}

void net_release(void) { acquired = 0; }
uint16_t net_port(void)
{
    if (++next_port < 49152) next_port = 49152;
    return next_port;
}

static void ethernet(uint8_t* output, const uint8_t* destination, uint16_t type)
{
    memcpy(output, destination, 6);
    memcpy(output + 6, mac, 6);
    net_write16(output + 12, type);
}

static void send_arp(unsigned op, const uint8_t* destination, const uint8_t* target)
{
    uint8_t output[ETH + ARP] = {0};
    ethernet(output, destination, ETH_ARP);
    uint8_t* arp = output + ETH;
    net_write16(arp, 1);
    net_write16(arp + 2, ETH_IPV4);
    arp[4] = 6; arp[5] = 4;
    net_write16(arp + 6, op);
    memcpy(arp + 8, mac, 6);
    memcpy(arp + 14, net_address, 4);
    if (op == 2) memcpy(arp + 18, destination, 6);
    memcpy(arp + 24, target, 4);
    ne2k_send(output, sizeof(output));
}

static const uint8_t* arp_frame(size_t size)
{
    const uint8_t* arp = frame + ETH;
    if (size < ETH + ARP || net_read16(frame + 12) != ETH_ARP ||
        net_read16(arp) != 1 || net_read16(arp + 2) != ETH_IPV4 ||
        arp[4] != 6 || arp[5] != 4 || memcmp(arp + 8, frame + 6, 6) ||
        memcmp(arp + 24, net_address, 4)) return 0;
    if (net_read16(arp + 6) == 1) send_arp(2, arp + 8, arp + 14);
    return arp;
}

void net_route_begin(struct net_arp_query* query, const uint8_t ip[4])
{
    memcpy(query->peer.ip, ip, 4);
    memcpy(query->hop, memcmp(ip, net_address, 3) ? net_gateway : ip, 4);
    query->attempts = 1;
    query->sent = pit_ticks();
    send_arp(1, broadcast, query->hop);
}

enum net_step net_route_step(struct net_arp_query* query)
{
    for (unsigned i = 0; i < 8; ++i) {
        size_t size = ne2k_receive(frame);
        if (!size) break;
        const uint8_t* a = arp_frame(size);
        if (a && net_read16(a + 6) == 2 && !memcmp(a + 14, query->hop, 4) &&
            !memcmp(a + 18, mac, 6)) {
            memcpy(query->peer.mac, a + 8, 6);
            return NET_DONE;
        }
    }
    uint32_t now = pit_ticks();
    if (now - query->sent >= NET_TIMEOUT) {
        if (query->attempts == 2) return NET_FAILED;
        ++query->attempts;
        query->sent = now;
        send_arp(1, broadcast, query->hop);
    }
    return NET_WAIT;
}

int net_route(const uint8_t ip[4], struct net_peer* peer)
{
    struct net_arp_query query;
    net_route_begin(&query, ip);
    enum net_step result;
    while ((result = net_route_step(&query)) == NET_WAIT) __asm__ volatile ("hlt");
    if (result == NET_FAILED) return 0;
    *peer = query.peer;
    return 1;
}

void net_send(const struct net_peer* peer, uint8_t protocol, const uint8_t* data, size_t size)
{
    if (size > NET_MTU - IP) return;
    uint8_t output[ETH + NET_MTU];
    ethernet(output, peer->mac, ETH_IPV4);
    uint8_t* ip = output + ETH;
    memset(ip, 0, IP);
    ip[0] = 0x45;
    net_write16(ip + 2, IP + size);
    net_write16(ip + 4, ++identification);
    net_write16(ip + 6, 0x4000);
    ip[8] = 64;
    ip[9] = protocol;
    memcpy(ip + 12, net_address, 4);
    memcpy(ip + 16, peer->ip, 4);
    net_write16(ip + 10, fold(add(0, ip, IP)));
    memcpy(ip + IP, data, size);
    ne2k_send(output, ETH + IP + size);
}

size_t net_receive(const struct net_peer* peer, uint8_t protocol, const uint8_t** data)
{
    size_t size = ne2k_receive(frame);
    arp_frame(size);
    const uint8_t* ip = frame + ETH;
    /* En SLIRP, las respuestas del DNS pueden llegar con la MAC del router.
     * Validar el destino Ethernet y el par IPv4; UDP/TCP comprueban puertos. */
    if (size < ETH + IP || net_read16(frame + 12) != ETH_IPV4 ||
        memcmp(frame, mac, 6) ||
        ip[0] != 0x45 || ip[9] != protocol || (net_read16(ip + 6) & 0xbfffu) ||
        memcmp(ip + 12, peer->ip, 4) || memcmp(ip + 16, net_address, 4) ||
        fold(add(0, ip, IP))) return 0;
    size_t total = net_read16(ip + 2);
    if (total < IP || total > size - ETH) return 0;
    *data = ip + IP;
    return total - IP;
}

void net_send_udp(const struct net_peer* peer, uint16_t from, uint16_t to, const uint8_t* data, size_t size)
{
    uint8_t packet[NET_MTU - IP];
    if (size > sizeof(packet) - UDP) return;
    net_write16(packet, from);
    net_write16(packet + 2, to);
    net_write16(packet + 4, UDP + size);
    net_write16(packet + 6, 0);
    memcpy(packet + UDP, data, size);
    net_send(peer, NET_UDP, packet, UDP + size);
}

size_t net_receive_udp(const struct net_peer* peer, uint16_t to, uint16_t* from, const uint8_t** data)
{
    const uint8_t* udp;
    size_t total = net_receive(peer, NET_UDP, &udp);
    if (total <= UDP || net_read16(udp + 2) != to || net_read16(udp + 4) != total) return 0;
    if (net_read16(udp + 6) && net_checksum(NET_UDP, peer->ip, net_address, udp, total)) return 0;
    *from = net_read16(udp);
    *data = udp + UDP;
    return total - UDP;
}

void net_print_ip(const uint8_t ip[4])
{
    for (unsigned i = 0; i < 4; ++i) {
        unsigned octet = ip[i];
        if (i) console_putc('.');
        if (octet >= 100) console_putc('0' + octet / 100);
        if (octet >= 10) console_putc('0' + octet / 10 % 10);
        console_putc('0' + octet % 10);
    }
}

void net_info_command(const char* args)
{
    if (*args) { console_line("Uso: netinfo"); return; }
    const char* error = net_acquire();
    if (error) { console_line(error); return; }
    console_write("NE2000 IPv4 "); net_print_ip(net_address); console_line("/24");
    console_write("Puerta de enlace: "); net_print_ip(net_gateway); console_putc('\n');
    console_write("DNS: "); net_print_ip(net_nameserver); console_putc('\n');
    struct net_peer peer;
    console_line(net_route(net_gateway, &peer) ? "ARP puerta de enlace: OK" : "ARP puerta de enlace: sin respuesta");
    net_release();
}
