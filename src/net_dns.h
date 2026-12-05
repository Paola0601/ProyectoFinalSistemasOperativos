#ifndef MINIOS_NET_DNS_H
#define MINIOS_NET_DNS_H
#include "net.h"

#define DNS_NAME_MAX 253
int dns_ipv4_literal(const char* text, uint8_t ip[4]);
/* net_start debe haberse ejecutado. NULL indica éxito. */
const char* dns_resolve(const char* name, uint8_t ip[4]);
void net_resolve_command(const char* name);
#endif
