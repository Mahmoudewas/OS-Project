/*
// shm_chat_gui_win.c
// Build: gcc shm_chat_gui_win.c -o shm_chat_gui.exe -mwindows
// Run:  shm_chat_gui.exe A
//       shm_chat_gui.exe B

#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "shm_chat_common.h"

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "kernel32.lib")

#define WIN_TITLE "SHM Chat (Windows API)"

// Named objects (use Global\\ if you want cross-session; Local\\ is fine for same user session)
const char *MAP_A_TO_B = "Local\\Chat_A_to_B_map";
const char *MAP_B_TO_A = "Local\\Chat_B_to_A_map";
const char *SEM_A_TO_B = "Local\\Chat_A_to_B_sem";
const char *SEM_B_TO_A = "Local\\Chat_B_to_A_sem";

HWND hTextDisplay = NULL, hEditInput = NULL, hSendButton = NULL;
HANDLE hMapMy = NULL, hMapPeer = NULL;
shm_msg_t *pMy = NULL, *pPeer = NULL;
HANDLE hSemMy = NULL, hSemPeer = NULL;
int isA = 0;
char roleChar = 'A';

// Forward
void SendMsgToPeer();
DWORD WINAPI RecvThread(LPVOID lpParam);

LRESULT CALLBACK WindowProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;

        case WM_COMMAND:
            if ((HWND)lParam == hSendButton) {
                SendMsgToPeer();
            }
            return 0;

        case WM_KEYDOWN:
            // If Enter pressed while main window has focus and edit is focused, send.
            if (wParam == VK_RETURN) {
                HWND focus = GetFocus();
                if (focus == hEditInput) {
                    SendMsgToPeer();
                    return 0;
                }
            }
            break;
    }
    return DefWindowProc(hwnd, uMsg, wParam, lParam);
}

void AppendTextToDisplay(const char *txt) {
    int len = GetWindowTextLength(hTextDisplay);
    SendMessage(hTextDisplay, EM_SETSEL, (WPARAM)len, (LPARAM)len);
    SendMessage(hTextDisplay, EM_REPLACESEL, FALSE, (LPARAM)txt);
    SendMessage(hTextDisplay, EM_SCROLLCARET, 0, 0);
}

void SendMsgToPeer() {
    char buf[MSG_SIZE];
    GetWindowText(hEditInput, buf, sizeof(buf));
    if (strlen(buf) == 0) return;

    // Copy to peer shared memory
    if (pPeer) {
        strncpy(pPeer->msg, buf, MSG_SIZE - 1);
        pPeer->msg[MSG_SIZE - 1] = '\0';
    }

    // Post (release) peer semaphore to notify
    if (hSemPeer) ReleaseSemaphore(hSemPeer, 1, NULL);

    // Show locally
    char out[MSG_SIZE + 32];
    snprintf(out, sizeof(out), "You: %s\r\n", buf);
    AppendTextToDisplay(out);

    SetWindowText(hEditInput, "");

    if (strcmp(buf, "/exit") == 0) {
        MessageBox(NULL, "You closed chat.", WIN_TITLE, MB_OK | MB_ICONINFORMATION);
        PostQuitMessage(0);
    }
}

DWORD WINAPI RecvThread(LPVOID lpParam) {
    (void)lpParam;
    DWORD waitRes;
    while (1) {
        if (!hSemMy) break;
        waitRes = WaitForSingleObject(hSemMy, INFINITE);
        if (waitRes == WAIT_OBJECT_0) {
            if (pMy && strlen(pMy->msg) > 0) {
                char out[MSG_SIZE + 32];
                snprintf(out, sizeof(out), "Peer: %s\r\n", pMy->msg);
                // UI ops from worker thread: safe to call SendMessage on controls
                AppendTextToDisplay(out);

                if (strncmp(pMy->msg, "/exit", 5) == 0) {
                    MessageBox(NULL, "Peer closed chat.", WIN_TITLE, MB_OK | MB_ICONINFORMATION);
                    PostQuitMessage(0);
                    break;
                }
            }
        } else {
            break;
        }
    }
    return 0;
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow) {
    // parse command-line (use __argv for proper args from gcc -mwindows)
    int argc = __argc;
    char **argv = __argv;
    if (argc < 2) {
        MessageBox(NULL, "Usage: shm_chat_gui.exe <A|B>", WIN_TITLE, MB_OK | MB_ICONERROR);
        return 1;
    }
    roleChar = argv[1][0];
    isA = (roleChar == 'A' || roleChar == 'a');

    const char *myMapName = isA ? MAP_B_TO_A : MAP_A_TO_B;    // I read from this
    const char *peerMapName = isA ? MAP_A_TO_B : MAP_B_TO_A;  // I write to this
    const char *mySemName = isA ? SEM_B_TO_A : SEM_A_TO_B;    // signaled by peer
    const char *peerSemName = isA ? SEM_A_TO_B : SEM_B_TO_A;  // I signal

    // Create or open file mappings (backed by system paging file)
    hMapPeer = CreateFileMappingA(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, sizeof(shm_msg_t), peerMapName);
    if (!hMapPeer) {
        MessageBox(NULL, "Failed CreateFileMapping for peer", WIN_TITLE, MB_OK | MB_ICONERROR);
        return 1;
    }
    pPeer = (shm_msg_t *)MapViewOfFile(hMapPeer, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(shm_msg_t));
    if (!pPeer) { MessageBox(NULL, "Failed MapViewOfFile (peer)", WIN_TITLE, MB_OK | MB_ICONERROR); return 1; }

    hMapMy = CreateFileMappingA(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, sizeof(shm_msg_t), myMapName);
    if (!hMapMy) {
        MessageBox(NULL, "Failed CreateFileMapping for my map", WIN_TITLE, MB_OK | MB_ICONERROR);
        return 1;
    }
    pMy = (shm_msg_t *)MapViewOfFile(hMapMy, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(shm_msg_t));
    if (!pMy) { MessageBox(NULL, "Failed MapViewOfFile (my)", WIN_TITLE, MB_OK | MB_ICONERROR); return 1; }

    // Initialize memory to empty strings (only on creation)
    // (safe to zero)
    memset(pPeer->msg, 0, MSG_SIZE);
    memset(pMy->msg, 0, MSG_SIZE);

    // Create or open semaphores with initial count 0
    hSemPeer = CreateSemaphoreA(NULL, 0, 1000, peerSemName);
    if (!hSemPeer) { MessageBox(NULL, "Failed CreateSemaphore (peer)", WIN_TITLE, MB_OK | MB_ICONERROR); return 1; }
    hSemMy = CreateSemaphoreA(NULL, 0, 1000, mySemName);
    if (!hSemMy) { MessageBox(NULL, "Failed CreateSemaphore (my)", WIN_TITLE, MB_OK | MB_ICONERROR); return 1; }

    // --- GUI setup ---
    const char CLASS_NAME[] = "ShmChatWindowClass";
    WNDCLASS wc = {0};
    wc.lpfnWndProc = WindowProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = CLASS_NAME;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    RegisterClass(&wc);

    HWND hwnd = CreateWindowEx(0, CLASS_NAME, WIN_TITLE,
        WS_OVERLAPPEDWINDOW & ~WS_THICKFRAME, CW_USEDEFAULT, CW_USEDEFAULT, 520, 430,
        NULL, NULL, hInstance, NULL);

    // TextBox (multiline read-only) for messages
    hTextDisplay = CreateWindowEx(0, "EDIT", "",
        WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_READONLY,
        10, 10, 480, 300, hwnd, NULL, hInstance, NULL);

    // EditBox for input (single-line)
    hEditInput = CreateWindowEx(0, "EDIT", "",
        WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
        10, 320, 380, 25, hwnd, NULL, hInstance, NULL);

    // Button Send
    hSendButton = CreateWindowEx(0, "BUTTON", "Send",
        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        400, 320, 90, 25, hwnd, NULL, hInstance, NULL);

    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    // Show role info
    char startupMsg[128];
    snprintf(startupMsg, sizeof(startupMsg), "Role %c started. Type messages and press Enter or Send. Type /exit to quit.\r\n", (isA ? 'A' : 'B'));
    AppendTextToDisplay(startupMsg);

    // Create receive thread
    HANDLE hThread = CreateThread(NULL, 0, RecvThread, NULL, 0, NULL);
    if (!hThread) { MessageBox(NULL, "Failed to create recv thread", WIN_TITLE, MB_OK | MB_ICONERROR); }

    // message loop
    MSG msg;
    while (GetMessage(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }

    // cleanup
    if (hThread) CloseHandle(hThread);
    if (pPeer) UnmapViewOfFile(pPeer);
    if (pMy) UnmapViewOfFile(pMy);
    if (hMapPeer) CloseHandle(hMapPeer);
    if (hMapMy) CloseHandle(hMapMy);
    if (hSemPeer) CloseHandle(hSemPeer);
    if (hSemMy) CloseHandle(hSemMy);

    return 0;
}
*/


// shm_chat_gui_win.c
// Build: gcc shm_chat_gui_win.c -o shm_chat_gui.exe -mwindows
// Run:  shm_chat_gui.exe A
//       shm_chat_gui.exe B

#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "shm_chat_common.h"

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "kernel32.lib")

#define WIN_TITLE "SHM Chat (Windows API)"

// Named objects (use Global\\ if you want cross-session; Local\\ is fine for same user session)
const char *MAP_A_TO_B = "Local\\Chat_A_to_B_map";
const char *MAP_B_TO_A = "Local\\Chat_B_to_A_map";
const char *SEM_A_TO_B = "Local\\Chat_A_to_B_sem";
const char *SEM_B_TO_A = "Local\\Chat_B_to_A_sem";

HWND hTextDisplay = NULL, hEditInput = NULL, hSendButton = NULL;
HANDLE hMapMy = NULL, hMapPeer = NULL;
shm_msg_t *pMy = NULL, *pPeer = NULL;
HANDLE hSemMy = NULL, hSemPeer = NULL;
int isA = 0;
char roleChar = 'A';

// Forward
void SendMsgToPeer();
DWORD WINAPI RecvThread(LPVOID lpParam);

LRESULT CALLBACK WindowProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;

        case WM_COMMAND:
            if ((HWND)lParam == hSendButton) {
                SendMsgToPeer();
            }
            return 0;

        case WM_KEYDOWN:
            // If Enter pressed while main window has focus and edit is focused, send.
            if (wParam == VK_RETURN) {
                HWND focus = GetFocus();
                if (focus == hEditInput) {
                    SendMsgToPeer();
                    return 0;
                }
            }
            break;
    }
    return DefWindowProc(hwnd, uMsg, wParam, lParam);
}

void AppendTextToDisplay(const char *txt) {
    int len = GetWindowTextLength(hTextDisplay);
    SendMessage(hTextDisplay, EM_SETSEL, (WPARAM)len, (LPARAM)len);
    SendMessage(hTextDisplay, EM_REPLACESEL, FALSE, (LPARAM)txt);
    SendMessage(hTextDisplay, EM_SCROLLCARET, 0, 0);
}

void SendMsgToPeer() {
    char buf[MSG_SIZE];
    GetWindowText(hEditInput, buf, sizeof(buf));
    if (strlen(buf) == 0) return;

    // Copy to peer shared memory
    if (pPeer) {
        strncpy(pPeer->msg, buf, MSG_SIZE - 1);
        pPeer->msg[MSG_SIZE - 1] = '\0';
    }

    // Post (release) peer semaphore to notify
    if (hSemPeer) ReleaseSemaphore(hSemPeer, 1, NULL);

    // Show locally
    char out[MSG_SIZE + 32];
    snprintf(out, sizeof(out), "You: %s\r\n", buf);
    AppendTextToDisplay(out);

    SetWindowText(hEditInput, "");

    if (strcmp(buf, "/exit") == 0) {
        MessageBox(NULL, "You closed chat.", WIN_TITLE, MB_OK | MB_ICONINFORMATION);
        PostQuitMessage(0);
    }
}

DWORD WINAPI RecvThread(LPVOID lpParam) {
    (void)lpParam;
    DWORD waitRes;
    while (1) {
        if (!hSemMy) break;
        waitRes = WaitForSingleObject(hSemMy, INFINITE);
        if (waitRes == WAIT_OBJECT_0) {
            if (pMy && strlen(pMy->msg) > 0) {
                char out[MSG_SIZE + 32];
                snprintf(out, sizeof(out), "Peer: %s\r\n", pMy->msg);
                // UI ops from worker thread: safe to call SendMessage on controls
                AppendTextToDisplay(out);

                if (strncmp(pMy->msg, "/exit", 5) == 0) {
                    MessageBox(NULL, "Peer closed chat.", WIN_TITLE, MB_OK | MB_ICONINFORMATION);
                    PostQuitMessage(0);
                    break;
                }
            }
        } else {
            break;
        }
    }
    return 0;
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow) {
    // التعديل المهم هنا: استخدم GetCommandLineA لفهم الـ arguments صح
    LPSTR cmdLine = GetCommandLineA();
    int argc = 0;
    LPWSTR* argvW = CommandLineToArgvW(GetCommandLineW(), &argc);
    
    // لو مش عايز تتعامل مع Unicode، استخدم التقسيم البسيط
    char* argv[3] = {0};
    char exeName[256] = {0};
    char roleArg[10] = {0};
    
    // نسخة مبسطة لتحليل سطر الأوامر
    if (strlen(cmdLine) > 0) {
        // ابحث عن A أو B في سطر الأوامر
        if (strstr(cmdLine, " A") || strstr(cmdLine, " a")) {
            roleChar = 'A';
            isA = 1;
        } else if (strstr(cmdLine, " B") || strstr(cmdLine, " b")) {
            roleChar = 'B';
            isA = 0;
        } else {
            // لو مفيش A أو B، استخدم أول حرف بعد المسافة
            char* space = strchr(cmdLine, ' ');
            if (space) {
                roleChar = *(space + 1);
                isA = (roleChar == 'A' || roleChar == 'a');
            } else {
                // لو مفيش arguments خالص، خلي A كـ default
                roleChar = 'A';
                isA = 1;
            }
        }
    }
    
    // بدل ما تعرض رسالة خطأ وتخرج، خلي A كـ default
    // if (argc < 2) {
    //     MessageBox(NULL, "Usage: shm_chat_gui.exe <A|B>", WIN_TITLE, MB_OK | MB_ICONERROR);
    //     return 1;
    // }

    const char *myMapName = isA ? MAP_B_TO_A : MAP_A_TO_B;    // I read from this
    const char *peerMapName = isA ? MAP_A_TO_B : MAP_B_TO_A;  // I write to this
    const char *mySemName = isA ? SEM_B_TO_A : SEM_A_TO_B;    // signaled by peer
    const char *peerSemName = isA ? SEM_A_TO_B : SEM_B_TO_A;  // I signal

    // Create or open file mappings (backed by system paging file)
    hMapPeer = CreateFileMappingA(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, sizeof(shm_msg_t), peerMapName);
    if (!hMapPeer) {
        char errMsg[256];
        sprintf(errMsg, "Failed CreateFileMapping for peer (Error: %lu)", GetLastError());
        MessageBox(NULL, errMsg, WIN_TITLE, MB_OK | MB_ICONERROR);
        return 1;
    }
    pPeer = (shm_msg_t *)MapViewOfFile(hMapPeer, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(shm_msg_t));
    if (!pPeer) { 
        char errMsg[256];
        sprintf(errMsg, "Failed MapViewOfFile (peer) (Error: %lu)", GetLastError());
        MessageBox(NULL, errMsg, WIN_TITLE, MB_OK | MB_ICONERROR); 
        return 1; 
    }

    hMapMy = CreateFileMappingA(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, sizeof(shm_msg_t), myMapName);
    if (!hMapMy) {
        char errMsg[256];
        sprintf(errMsg, "Failed CreateFileMapping for my map (Error: %lu)", GetLastError());
        MessageBox(NULL, errMsg, WIN_TITLE, MB_OK | MB_ICONERROR);
        return 1;
    }
    pMy = (shm_msg_t *)MapViewOfFile(hMapMy, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(shm_msg_t));
    if (!pMy) { 
        char errMsg[256];
        sprintf(errMsg, "Failed MapViewOfFile (my) (Error: %lu)", GetLastError());
        MessageBox(NULL, errMsg, WIN_TITLE, MB_OK | MB_ICONERROR); 
        return 1; 
    }

    // Initialize memory to empty strings (only on creation)
    // (safe to zero)
    memset(pPeer->msg, 0, MSG_SIZE);
    memset(pMy->msg, 0, MSG_SIZE);

    // Create or open semaphores with initial count 0
    hSemPeer = CreateSemaphoreA(NULL, 0, 1000, peerSemName);
    if (!hSemPeer) { 
        char errMsg[256];
        sprintf(errMsg, "Failed CreateSemaphore (peer) (Error: %lu)", GetLastError());
        MessageBox(NULL, errMsg, WIN_TITLE, MB_OK | MB_ICONERROR); 
        return 1; 
    }
    hSemMy = CreateSemaphoreA(NULL, 0, 1000, mySemName);
    if (!hSemMy) { 
        char errMsg[256];
        sprintf(errMsg, "Failed CreateSemaphore (my) (Error: %lu)", GetLastError());
        MessageBox(NULL, errMsg, WIN_TITLE, MB_OK | MB_ICONERROR); 
        return 1; 
    }

    // --- GUI setup ---
    const char CLASS_NAME[] = "ShmChatWindowClass";
    WNDCLASS wc = {0};
    wc.lpfnWndProc = WindowProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = CLASS_NAME;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    RegisterClass(&wc);

    HWND hwnd = CreateWindowEx(0, CLASS_NAME, WIN_TITLE,
        WS_OVERLAPPEDWINDOW & ~WS_THICKFRAME, CW_USEDEFAULT, CW_USEDEFAULT, 520, 430,
        NULL, NULL, hInstance, NULL);

    if (!hwnd) {
        MessageBox(NULL, "Failed to create window", WIN_TITLE, MB_OK | MB_ICONERROR);
        return 1;
    }

    // TextBox (multiline read-only) for messages
    hTextDisplay = CreateWindowEx(0, "EDIT", "",
        WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_READONLY,
        10, 10, 480, 300, hwnd, NULL, hInstance, NULL);

    // EditBox for input (single-line)
    hEditInput = CreateWindowEx(0, "EDIT", "",
        WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
        10, 320, 380, 25, hwnd, NULL, hInstance, NULL);

    // Button Send
    hSendButton = CreateWindowEx(0, "BUTTON", "Send",
        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        400, 320, 90, 25, hwnd, NULL, hInstance, NULL);

    // Set font for better appearance
    HFONT hFont = CreateFont(16, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, 
                             DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, 
                             DEFAULT_QUALITY, DEFAULT_PITCH | FF_DONTCARE, "Segoe UI");
    if (hFont) {
        SendMessage(hTextDisplay, WM_SETFONT, (WPARAM)hFont, TRUE);
        SendMessage(hEditInput, WM_SETFONT, (WPARAM)hFont, TRUE);
        SendMessage(hSendButton, WM_SETFONT, (WPARAM)hFont, TRUE);
    }

    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    // Show role info
    char startupMsg[128];
    snprintf(startupMsg, sizeof(startupMsg), "=== Role %c started ===\r\nType messages and press Enter or Send.\r\nType /exit to quit.\r\n\r\n", 
             (isA ? 'A' : 'B'));
    AppendTextToDisplay(startupMsg);

    // Create receive thread
    HANDLE hThread = CreateThread(NULL, 0, RecvThread, NULL, 0, NULL);
    if (!hThread) { 
        MessageBox(NULL, "Failed to create recv thread", WIN_TITLE, MB_OK | MB_ICONERROR); 
    }

    // Focus on input box
    SetFocus(hEditInput);

    // message loop
    MSG msg;
    while (GetMessage(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }

    // cleanup
    if (hThread) CloseHandle(hThread);
    if (pPeer) UnmapViewOfFile(pPeer);
    if (pMy) UnmapViewOfFile(pMy);
    if (hMapPeer) CloseHandle(hMapPeer);
    if (hMapMy) CloseHandle(hMapMy);
    if (hSemPeer) CloseHandle(hSemPeer);
    if (hSemMy) CloseHandle(hSemMy);

    return 0;
}