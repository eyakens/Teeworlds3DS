#ifndef TEEWORLDS_3DS_PNG_READER_H
#define TEEWORLDS_3DS_PNG_READER_H
// Row -1 announces dimensions/format before pixels. All rows are top-down,
// RGB8 or RGBA8, with no color reduction, scaling or premultiplication.
typedef bool (*NativePngRow)(void *pUser,int W,int H,int Channels,int Row,const unsigned char *pPixels);
bool NativeReadPng(const char *pPath,NativePngRow Callback,void *pUser,char *pError,int ErrorSize);
#endif
