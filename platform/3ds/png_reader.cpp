#include "png_reader.h"
#include "platform.h"
#include <png.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace
{
struct CReadState
{
	png_structp m_pPng;
	png_infop m_pInfo;
	FILE *m_pFile;
	unsigned char *m_pRow;
	char *m_pError;
	int m_ErrorSize;
};
void PngError(png_structp pPng,png_const_charp pMessage)
{
	CReadState *pState=(CReadState *)png_get_error_ptr(pPng);
	snprintf(pState->m_pError,pState->m_ErrorSize,"%s",pMessage);
	longjmp(png_jmpbuf(pPng),1);
}
void PngWarning(png_structp,png_const_charp) {}
void Close(CReadState *pState)
{
	if(pState->m_pPng) png_destroy_read_struct(&pState->m_pPng,pState->m_pInfo?&pState->m_pInfo:NULL,NULL);
	if(pState->m_pFile) fclose(pState->m_pFile);
	free(pState->m_pRow);free(pState);
}
}

bool NativeReadPng(const char *pPath,NativePngRow Callback,void *pUser,char *pError,int ErrorSize)
{
	pError[0]=0;
	// Mutable cleanup state must survive libpng's longjmp; keep it off stack.
	CReadState *pState=(CReadState *)calloc(1,sizeof(CReadState));
	if(!pState) { snprintf(pError,ErrorSize,"Not enough RAM for PNG reader");return false; }
	pState->m_pError=pError;pState->m_ErrorSize=ErrorSize;
	pState->m_pFile=fopen(pPath,"rb");
	if(!pState->m_pFile) { snprintf(pError,ErrorSize,"Cannot open PNG file");Close(pState);return false; }
	pState->m_pPng=png_create_read_struct(PNG_LIBPNG_VER_STRING,pState,PngError,PngWarning);
	if(!pState->m_pPng) { snprintf(pError,ErrorSize,"Not enough RAM for PNG decoder");Close(pState);return false; }
	if(setjmp(png_jmpbuf(pState->m_pPng))) { Close(pState);return false; }
	pState->m_pInfo=png_create_info_struct(pState->m_pPng);
	if(!pState->m_pInfo) png_error(pState->m_pPng,"Not enough RAM for PNG header");
	png_set_user_limits(pState->m_pPng,4096,4096);
	png_set_chunk_malloc_max(pState->m_pPng,1024*1024);
	png_set_chunk_cache_max(pState->m_pPng,16);
	png_init_io(pState->m_pPng,pState->m_pFile);
	png_read_info(pState->m_pPng,pState->m_pInfo);
	png_uint_32 W,H;int Depth,Type,Interlace;
	png_get_IHDR(pState->m_pPng,pState->m_pInfo,&W,&H,&Depth,&Type,&Interlace,NULL,NULL);
	if(!W || !H || W>4096 || H>4096 || Interlace!=PNG_INTERLACE_NONE)
		png_error(pState->m_pPng,"Unsupported PNG dimensions or interlacing");
	if(Depth==16) png_error(pState->m_pPng,"16-bit PNG is unsupported (no lossy conversion)");
	if(Type==PNG_COLOR_TYPE_PALETTE) png_set_palette_to_rgb(pState->m_pPng);
	if(Type==PNG_COLOR_TYPE_GRAY && Depth<8) png_set_expand_gray_1_2_4_to_8(pState->m_pPng);
	if(png_get_valid(pState->m_pPng,pState->m_pInfo,PNG_INFO_tRNS)) png_set_tRNS_to_alpha(pState->m_pPng);
	if(Type==PNG_COLOR_TYPE_GRAY || Type==PNG_COLOR_TYPE_GRAY_ALPHA) png_set_gray_to_rgb(pState->m_pPng);
	png_read_update_info(pState->m_pPng,pState->m_pInfo);
	int Channels=png_get_channels(pState->m_pPng,pState->m_pInfo);
	size_t RowSize=png_get_rowbytes(pState->m_pPng,pState->m_pInfo);
	if((Channels!=3 && Channels!=4) || RowSize!=(size_t)W*Channels)
		png_error(pState->m_pPng,"Unsupported decoded PNG pixel format");
	if(!Callback(pUser,W,H,Channels,-1,NULL)) png_error(pState->m_pPng,"Cannot allocate PNG destination");
	pState->m_pRow=(unsigned char *)malloc(RowSize);
	if(!pState->m_pRow) png_error(pState->m_pPng,"Not enough RAM for PNG row");
	for(unsigned Row=0;Row<H;Row++)
	{
		png_read_row(pState->m_pPng,pState->m_pRow,NULL);
		if(!Callback(pUser,W,H,Channels,Row,pState->m_pRow)) png_error(pState->m_pPng,"Cannot store PNG row");
		if((Row&31)==0) NativeNetworkPoll();
	}
	png_read_end(pState->m_pPng,NULL);
	Close(pState);return true;
}
