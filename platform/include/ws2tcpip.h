#pragma once
/* Minimal ws2tcpip.h stub for AArch64 COFF compilation of f4_decomp. */
#include "winsock2.h"
#ifndef IPPROTO_IPV6
#define IPPROTO_IPV6 41
#endif
#ifndef IPV6_V6ONLY
#define IPV6_V6ONLY 27
#endif
#ifndef SO_REUSEADDR
#define SO_REUSEADDR 0x0004
#endif
#ifndef SOL_SOCKET
#define SOL_SOCKET 0xffff
#endif
#ifdef __cplusplus
extern "C" {
#endif
int setsockopt(unsigned long long s, int level, int optname, const char* optval, int optlen);
#ifdef __cplusplus
}
#endif
