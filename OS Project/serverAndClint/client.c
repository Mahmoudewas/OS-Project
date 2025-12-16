/* client.c */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#define PORT 9000
#define BUFFER_SIZE 1024

SOCKET sockfd;

DWORD WINAPI recv_thread(LPVOID arg) {
    char buf[BUFFER_SIZE];
    while (1) {
        int r = recv(sockfd, buf, sizeof(buf)-1, 0);
        if (r <= 0) {
            printf("Disconnected from server.\n");
            exit(0);
        }
        buf[r] = '\0';
        printf("%s", buf);
    }
    return 0;
}

int main(int argc, char *argv[]) {
    if (argc < 2) { printf("Usage: %s <server-ip>\n", argv[0]); return 1; }
    const char *server_ip = argv[1];

    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2,2), &wsa) != 0) {
        printf("WSAStartup failed.\n");
        return 1;
    }

    sockfd = socket(AF_INET, SOCK_STREAM, 0);
    if (sockfd == INVALID_SOCKET) { perror("socket"); return 1; }

    struct sockaddr_in servaddr;
    servaddr.sin_family = AF_INET;
    servaddr.sin_port = htons(PORT);
    servaddr.sin_addr.s_addr = inet_addr(server_ip);

    if (connect(sockfd, (struct sockaddr*)&servaddr, sizeof(servaddr)) < 0) {
        perror("connect");
        return 1;
    }

    printf("Connected to %s:%d\n", server_ip, PORT);

    HANDLE tid = CreateThread(NULL, 0, recv_thread, NULL, 0, NULL);

    char msg[BUFFER_SIZE];
    while (fgets(msg, sizeof(msg), stdin) != NULL) {
        send(sockfd, msg, strlen(msg), 0);
    }

    closesocket(sockfd);
    WSACleanup();
    return 0;
}
