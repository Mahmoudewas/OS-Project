#ifndef SHM_CHAT_COMMON_H
#define SHM_CHAT_COMMON_H

#define MSG_SIZE 256

typedef struct {
    char msg[MSG_SIZE];
} shm_msg_t;

#endif // SHM_CHAT_COMMON_H



//   طريقه تشغيل البرنامج من الترمنال
// cd "C:\Users\start\Desktop\OS Project\sharedMomery"
/*
gcc shm_chat_gui.c -o chat.exe -mwindows  =>  دى عشان البرنامج يبدا -1

A => chat.exe A
B => chat.exe B

*/