#ifndef MINIOS_NET_DNS_H
#define MINIOS_NET_DNS_H
#include "net.h"

#define DNS_NAME_MAX 253
struct dns_query {
    struct net_arp_query route;
    uint8_t wire[DNS_NAME_MAX + 20];
    char name[DNS_NAME_MAX + 1];
    size_t size;
    uint32_t sent;
    uint16_t port, id;
    unsigned attempts;
    const char* error;
};

int dns_ipv4_literal(const char* text, uint8_t ip[4]);
/* El llamador reserva la interfaz hasta que termine la consulta. */
int dns_begin(struct dns_query* query, const char* name);
enum net_step dns_step(struct dns_query* query, uint8_t ip[4]);
void net_resolve_command(const char* name);
#endif
