#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <stdio.h>

#pragma comment(lib, "ws2_32.lib") // لربط مكتبة WinSock

HWND hTextDisplay, hEditInput, hSendButton;
SOCKET sockfd;

// Thread لاستقبال الرسائل من السيرفر
DWORD WINAPI recv_thread(LPVOID lpParam) {
    char buf[1024];
    while (1) {
        int r = recv(sockfd, buf, sizeof(buf) - 1, 0);
        if (r <= 0) break; // لو السيرفر فصل
        buf[r] = '\0';
        int len = GetWindowTextLength(hTextDisplay);
        SendMessage(hTextDisplay, EM_SETSEL, (WPARAM)len, (LPARAM)len);
        SendMessage(hTextDisplay, EM_REPLACESEL, FALSE, (LPARAM)buf);
        SendMessage(hTextDisplay, EM_REPLACESEL, FALSE, (LPARAM)"\r\n");
    }
    MessageBox(NULL, "Disconnected from server", "Info", MB_OK);
    closesocket(sockfd);
    WSACleanup();
    PostQuitMessage(0);
    return 0;
}

// زر Send والإدخال
LRESULT CALLBACK WindowProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch(uMsg) {
        case WM_DESTROY:
            closesocket(sockfd);
            WSACleanup();
            PostQuitMessage(0);
            return 0;
        case WM_COMMAND:
            if ((HWND)lParam == hSendButton) {
                char msg[1024];
                GetWindowText(hEditInput, msg, sizeof(msg));
                if (strlen(msg) > 0) {
                    send(sockfd, msg, strlen(msg), 0); // إرسال الرسالة للسيرفر
                    SetWindowText(hEditInput, ""); // مسح نص الإدخال بعد الإرسال
                }
            }
            return 0;
    }
    return DefWindowProc(hwnd, uMsg, wParam, lParam);
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow) {
    const char CLASS_NAME[] = "ChatClientWindow";

    WNDCLASS wc = {0};
    wc.lpfnWndProc = WindowProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = CLASS_NAME;

    RegisterClass(&wc);

    HWND hwnd = CreateWindowEx(
        0,
        CLASS_NAME,
        "Chat Client",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, 500, 400,
        NULL, NULL, hInstance, NULL
    );

    if (hwnd == NULL) return 0;

    // TextBox لعرض الرسائل
    hTextDisplay = CreateWindowEx(0, "EDIT", "", 
        WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_READONLY,
        10, 10, 460, 280, hwnd, NULL, hInstance, NULL);

    // EditBox لكتابة الرسائل
    hEditInput = CreateWindowEx(0, "EDIT", "",
        WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
        10, 300, 360, 25, hwnd, NULL, hInstance, NULL);

    // زر Send
    hSendButton = CreateWindowEx(0, "BUTTON", "Send",
        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        380, 300, 90, 25, hwnd, NULL, hInstance, NULL);

    ShowWindow(hwnd, nCmdShow);

    // --- إعداد WinSock ---
    WSADATA wsa;
    WSAStartup(MAKEWORD(2,2), &wsa);

    sockfd = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in servaddr;
    servaddr.sin_family = AF_INET;
    servaddr.sin_port = htons(9000);
    servaddr.sin_addr.s_addr = inet_addr("127.0.0.1"); // عنوان السيرفر

    if (connect(sockfd, (struct sockaddr*)&servaddr, sizeof(servaddr)) < 0) {
        MessageBox(hwnd, "Failed to connect to server", "Error", MB_OK);
        return 0;
    }

    // --- تشغيل Thread استقبال الرسائل ---
    DWORD threadId;
    CreateThread(NULL, 0, recv_thread, NULL, 0, &threadId);

    MSG msg = {0};
    while (GetMessage(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }

    return 0;
}