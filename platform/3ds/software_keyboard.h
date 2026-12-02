#ifndef TEEWORLDS_3DS_SOFTWARE_KEYBOARD_H
#define TEEWORLDS_3DS_SOFTWARE_KEYBOARD_H
#include <3ds.h>
#include <stddef.h>
SwkbdButton NativeSoftwareKeyboard(SwkbdState *pState,char *pText,size_t Size,bool Online);
#endif
