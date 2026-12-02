#ifndef TEEWORLDS_3DS_TEXTURE_BACKING_H
#define TEEWORLDS_3DS_TEXTURE_BACKING_H
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

// Lossless bounded-memory encoder. One active stream per texture-page column;
// never reserve compressBound(full image) or a full decoded PNG as scratch.
struct CTwTextureEncoder
{
	z_stream m_Stream;
	unsigned char *m_pData;
	size_t m_Size,m_Capacity,m_Limit,m_Expected,m_Received;
	bool m_Active;
};
static inline void TwTextureEncoderClose(CTwTextureEncoder *p)
{
	if(p->m_Active) deflateEnd(&p->m_Stream);
	free(p->m_pData);memset(p,0,sizeof(*p));
}
static inline bool TwTextureEncoderOpen(CTwTextureEncoder *p,size_t Bytes)
{
	memset(p,0,sizeof(*p));
	if(deflateInit2(&p->m_Stream,Z_BEST_SPEED,Z_DEFLATED,12,4,Z_DEFAULT_STRATEGY)!=Z_OK) return false;
	p->m_Active=true;p->m_Expected=Bytes;p->m_Limit=deflateBound(&p->m_Stream,Bytes);
	return true;
}
static inline bool TwTextureEncoderWrite(CTwTextureEncoder *p,const unsigned char *pData,size_t Bytes,bool Finish)
{
	if(!p->m_Active || Bytes>p->m_Expected-p->m_Received) return false;
	p->m_Received+=Bytes;
	if(Finish && p->m_Received!=p->m_Expected) return false;
	p->m_Stream.next_in=(Bytef *)pData;p->m_Stream.avail_in=Bytes;
	for(;;)
	{
		if(p->m_Size==p->m_Capacity)
		{
			size_t Capacity=p->m_Capacity?p->m_Capacity*2:1024;
			if(Capacity>p->m_Limit) Capacity=p->m_Limit;
			if(Capacity<=p->m_Capacity) return false;
			void *pNew=realloc(p->m_pData,Capacity);if(!pNew) return false;
			p->m_pData=(unsigned char *)pNew;p->m_Capacity=Capacity;
		}
		p->m_Stream.next_out=p->m_pData+p->m_Size;p->m_Stream.avail_out=p->m_Capacity-p->m_Size;
		int Result=deflate(&p->m_Stream,Finish?Z_FINISH:Z_NO_FLUSH);
		p->m_Size=p->m_Capacity-p->m_Stream.avail_out;
		if(Finish && Result==Z_STREAM_END) return true;
		if(Result!=Z_OK) return false;
		if(!Finish && !p->m_Stream.avail_in) return true;
	}
}
static inline unsigned char *TwTextureEncoderTake(CTwTextureEncoder *p,uLongf *pSize)
{
	*pSize=p->m_Size;
	void *pSmall=realloc(p->m_pData,p->m_Size);if(pSmall) p->m_pData=(unsigned char *)pSmall;
	unsigned char *pData=p->m_pData;p->m_pData=NULL;
	TwTextureEncoderClose(p);return pData;
}
#endif
