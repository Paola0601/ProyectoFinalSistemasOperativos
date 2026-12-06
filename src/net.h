#ifndef MINIOS_NET_H
#define MINIOS_NET_H
#include "types.h"

enum { NET_TCP = 6, NET_UDP = 17, NET_MTU = 1500, NET_TIMEOUT = 100 };
struct net_peer { uint8_t ip[4], mac[6]; };
enum net_step { NET_FAILED = -1, NET_WAIT, NET_DONE };
struct net_arp_query {
    struct net_peer peer;
    uint8_t hop[4];
    uint32_t sent;
    unsigned attempts;
};
extern const uint8_t net_address[4], net_gateway[4], net_nameserver[4];

uint16_t net_read16(const uint8_t* p);
uint32_t net_read32(const uint8_t* p);
void net_write16(uint8_t* p, uint16_t value);
void net_write32(uint8_t* p, uint32_t value);
/* Una operación comparte el controlador y su búfer de recepción. */
const char* net_acquire(void);
void net_release(void);
uint16_t net_port(void);
void net_route_begin(struct net_arp_query* query, const uint8_t ip[4]);
enum net_step net_route_step(struct net_arp_query* query);
int net_route(const uint8_t ip[4], struct net_peer* peer);
void net_print_ip(const uint8_t ip[4]);
uint16_t net_checksum(uint8_t protocol, const uint8_t source[4], const uint8_t destination[4],
                     const uint8_t* data, size_t size);
/* La recepción apunta a un búfer válido hasta la próxima lectura. */
void net_send(const struct net_peer* peer, uint8_t protocol, const uint8_t* data, size_t size);
size_t net_receive(const struct net_peer* peer, uint8_t protocol, const uint8_t** data);
void net_send_udp(const struct net_peer* peer, uint16_t from, uint16_t to, const uint8_t* data, size_t size);
size_t net_receive_udp(const struct net_peer* peer, uint16_t to, uint16_t* from, const uint8_t** data);
void net_info_command(const char* args);
#endif
