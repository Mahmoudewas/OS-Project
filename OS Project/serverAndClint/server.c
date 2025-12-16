/* server.c */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#define PORT 9000
#define MAX_CLIENTS 100
#define BUFFER_SIZE 1024

SOCKET client_socks[MAX_CLIENTS];
int client_count = 0;
CRITICAL_SECTION clients_mutex;

void broadcast_message(const char *msg, SOCKET exclude_sock) {
    EnterCriticalSection(&clients_mutex);
    for (int i = 0; i < client_count; ++i) {
        SOCKET sock = client_socks[i];
        if (sock != exclude_sock) {
            send(sock, msg, strlen(msg), 0);
        }
    }
    LeaveCriticalSection(&clients_mutex);
}

void remove_client(SOCKET sock) {
    EnterCriticalSection(&clients_mutex);
    int idx = -1;
    for (int i = 0; i < client_count; ++i) {
        if (client_socks[i] == sock) { idx = i; break; }
    }
    if (idx != -1) {
        for (int j = idx; j < client_count - 1; ++j) client_socks[j] = client_socks[j+1];
        client_count--;
    }
    LeaveCriticalSection(&clients_mutex);
}

DWORD WINAPI handle_client(LPVOID arg) {
    SOCKET sock = *(SOCKET*)arg;
    free(arg);
    char buf[BUFFER_SIZE];
    while (1) {
        int r = recv(sock, buf, sizeof(buf)-1, 0);
        if (r <= 0) break;
        buf[r] = '\0';
        broadcast_message(buf, sock);
    }
    closesocket(sock);
    remove_client(sock);
    return 0;
}

int main() {
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2,2), &wsa) != 0) {
        printf("WSAStartup failed.\n");
        return 1;
    }

    InitializeCriticalSection(&clients_mutex);

    SOCKET server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd == INVALID_SOCKET) { perror("socket"); return 1; }

    struct sockaddr_in address;
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = INADDR_ANY;
    address.sin_port = htons(PORT);

    if (bind(server_fd, (struct sockaddr*)&address, sizeof(address)) == SOCKET_ERROR) {
        perror("bind"); return 1;
    }

    if (listen(server_fd, 10) == SOCKET_ERROR) { perror("listen"); return 1; }
    printf("Server listening on port %d\n", PORT);

    while (1) {
        SOCKET new_sock = accept(server_fd, NULL, NULL);
        if (new_sock == INVALID_SOCKET) { perror("accept"); continue; }

        EnterCriticalSection(&clients_mutex);
        if (client_count >= MAX_CLIENTS) {
            closesocket(new_sock);
            LeaveCriticalSection(&clients_mutex);
            continue;
        }
        client_socks[client_count++] = new_sock;
        LeaveCriticalSection(&clients_mutex);

        SOCKET *pclient = malloc(sizeof(SOCKET));
        *pclient = new_sock;
        CreateThread(NULL, 0, handle_client, pclient, 0, NULL);

        char announce[BUFFER_SIZE];
        snprintf(announce, sizeof(announce), "A new user joined. Current users: %d\n", client_count);
        broadcast_message(announce, -1);
    }

    closesocket(server_fd);
    WSACleanup();
    DeleteCriticalSection(&clients_mutex);
    return 0;
}












//   طريقه تشغيل البرنامج من الترمنال
// cd "C:\Users\start\Desktop\OS Project\serverAndClint"

/*
1- gcc guiClint.c -o guiClint.exe -mwindows -lws2_32

Server =>  .\server.exe 

Clints =>  .\guiClint.exe


*/