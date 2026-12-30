#pragma once
/* Minimal winsock2.h stub for AArch64 COFF compilation of f4_decomp.
 * Networking is intentionally disabled on Switch (fo4_disabled_middleware.c). */
#include "windows.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef UINT_PTR SOCKET;
#define INVALID_SOCKET ((SOCKET)(~(SOCKET)0))
#define SOCKET_ERROR   (-1)
#define AF_INET        2
#define SOCK_STREAM    1
#define SOCK_DGRAM     2
#define IPPROTO_TCP    6
#define IPPROTO_UDP    17
#define WSAEWOULDBLOCK 10035

typedef struct fd_set {
    unsigned int fd_count;
    SOCKET fd_array[64];
} fd_set;

typedef struct WSAData {
    WORD wVersion;
    WORD wHighVersion;
    char szDescription[257];
    char szSystemStatus[129];
    unsigned short iMaxSockets;
    unsigned short iMaxUdpDg;
    char* lpVendorInfo;
} WSADATA, *LPWSADATA;

typedef struct in_addr {
    union {
        struct { unsigned char s_b1, s_b2, s_b3, s_b4; } S_un_b;
        unsigned int S_addr;
    } S_un;
} IN_ADDR;

typedef struct sockaddr {
    unsigned short sa_family;
    char sa_data[14];
} SOCKADDR;

typedef struct sockaddr_in {
    short sin_family;
    unsigned short sin_port;
    IN_ADDR sin_addr;
    char sin_zero[8];
} SOCKADDR_IN;

int WSAStartup(WORD, LPWSADATA);
int WSACleanup(void);
int WSAGetLastError(void);
int closesocket(SOCKET);
int __WSAFDIsSet(SOCKET, fd_set*);

#ifdef __cplusplus
}
#endif
