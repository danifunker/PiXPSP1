// fwlisten.c: a program that listens, for the tests of the PiXP Firewall. PiXP: written for the port.
//
//   fwlisten PORT [SECONDS]
//
// Listens on TCP PORT and is bound to UDP PORT, for SECONDS (default 600). Whoever connects to the TCP port
// gets the line "fwlisten PORT"; whoever sends a datagram to the UDP port gets it back. The firewall is told
// of both sockets by the Winsock provider: with the firewall on, the ports answer from outside only when this
// program is an authorized application, and the user is shown the program when it is in no list.
// A test program: it is not installed.

#include <winsock2.h>
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>

int __cdecl main(int argc, char** argv)
{
    WSADATA wsa; SOCKET t, u; struct sockaddr_in a; int port, seconds = 600; DWORD end; char line[64];

    if (argc < 2 || (port = atoi(argv[1])) < 1 || port > 65535) { printf("usage: fwlisten PORT [SECONDS]\n"); return 2; }
    if (argc > 2) seconds = atoi(argv[2]);
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) { printf("fwlisten: no Winsock\n"); return 1; }
    memset(&a, 0, sizeof(a)); a.sin_family = AF_INET; a.sin_port = htons((u_short)port);
    t = socket(AF_INET, SOCK_STREAM, 0); u = socket(AF_INET, SOCK_DGRAM, 0);
    if (bind(t, (struct sockaddr*)&a, sizeof(a)) != 0 || listen(t, 5) != 0) { printf("fwlisten: TCP %d: error %d\n", port, WSAGetLastError()); return 1; }
    if (bind(u, (struct sockaddr*)&a, sizeof(a)) != 0) { printf("fwlisten: UDP %d: error %d\n", port, WSAGetLastError()); return 1; }
    printf("fwlisten: listening on TCP and UDP %d for %d s\n", port, seconds); fflush(stdout);
    sprintf(line, "fwlisten %d\r\n", port);
    end = GetTickCount() + seconds * 1000;
    while ((LONG)(end - GetTickCount()) > 0) {
        fd_set r; struct timeval tv = { 1, 0 };
        FD_ZERO(&r); FD_SET(t, &r); FD_SET(u, &r);
        if (select(0, &r, NULL, NULL, &tv) <= 0) continue;
        if (FD_ISSET(t, &r)) {
            SOCKET c = accept(t, NULL, NULL);
            if (c != INVALID_SOCKET) { send(c, line, (int)strlen(line), 0); printf("fwlisten: a TCP connection\n"); fflush(stdout); closesocket(c); }
        }
        if (FD_ISSET(u, &r)) {
            char buf[512]; struct sockaddr_in from; int fl = sizeof(from);
            int n = recvfrom(u, buf, sizeof(buf), 0, (struct sockaddr*)&from, &fl);
            if (n >= 0) { sendto(u, buf, n, 0, (struct sockaddr*)&from, fl); printf("fwlisten: a UDP datagram\n"); fflush(stdout); }
        }
    }
    closesocket(t); closesocket(u);
    WSACleanup();
    return 0;
}
