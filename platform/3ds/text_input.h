#ifndef TEEWORLDS_3DS_TEXT_INPUT_H
#define TEEWORLDS_3DS_TEXT_INPUT_H
void NativeSetTextFocus(bool Chat,bool Console);
bool NativeChatActive();
bool NativeConsoleActive();
bool NativeKeyboardNetworkActive();
typedef const char *(*FNativeTextGet)(void *);
typedef void (*FNativeTextClear)(void *);
void NativeRegisterTextEditor(int Editor,void *pUser,FNativeTextGet Get,FNativeTextClear Clear);
#endif
