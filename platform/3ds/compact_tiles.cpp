#include "compact_tiles.h"
#include <engine/shared/datafile.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include <stdint.h>
#include <new>

CNativeTileLayer::CNativeTileLayer() : m_pRows(0),m_pRuns(0),m_Width(0),m_Height(0),m_RunCount(0) {}
CNativeTileLayer::~CNativeTileLayer() { free(m_pRows);free(m_pRuns); }
bool CNativeTileLayer::Build(const CTile *pTiles,unsigned Width,unsigned Height)
{
	if(m_pRows || !pTiles || !Width || !Height || (uint64_t)Width*Height>INT_MAX/4) return false;
	unsigned Runs=0;
	for(unsigned y=0;y<Height;y++) for(unsigned x=0;x<Width;)
	{
		const CTile &Tile=pTiles[y*Width+x++];
		while(x<Width && memcmp(&Tile,&pTiles[y*Width+x],sizeof(CTile))==0) x++;
		Runs++;
	}
	uint64_t Bytes=(uint64_t)Runs*sizeof(CRun)+((uint64_t)Height+1)*sizeof(unsigned);
	if(Bytes>=(uint64_t)Width*Height*sizeof(CTile)) return false; // Dense fallback, not a lossy conversion.
	unsigned *pRows=(unsigned *)malloc((Height+1)*sizeof(unsigned));
	CRun *pRuns=(CRun *)malloc(Runs*sizeof(CRun));
	if(!pRows || !pRuns) { free(pRows);free(pRuns);return false; }
	unsigned Out=0;
	for(unsigned y=0;y<Height;y++)
	{
		pRows[y]=Out;
		for(unsigned x=0;x<Width;)
		{
			CTile Tile=pTiles[y*Width+x++];
			while(x<Width && memcmp(&Tile,&pTiles[y*Width+x],sizeof(CTile))==0) x++;
			pRuns[Out].m_End=x;pRuns[Out++].m_Tile=Tile;
		}
	}
	pRows[Height]=Out;m_pRows=pRows;m_pRuns=pRuns;m_Width=Width;m_Height=Height;m_RunCount=Runs;
	return true;
}
CTile CNativeTileLayer::At(unsigned Index) const
{
	CTile Empty={};if(!m_pRows || Index>=Count()) return Empty;
	return AtXY(Index%m_Width,Index/m_Width);
}
CTile CNativeTileLayer::AtXY(unsigned X,unsigned Y) const
{
	CTile Empty={};if(!m_pRows || X>=m_Width || Y>=m_Height) return Empty;
	unsigned Lo=m_pRows[Y],Hi=m_pRows[Y+1];
	while(Lo<Hi) { unsigned Mid=Lo+(Hi-Lo)/2;if(m_pRuns[Mid].m_End<=X) Lo=Mid+1;else Hi=Mid; }
	return Lo<m_pRows[Y+1]?m_pRuns[Lo].m_Tile:Empty;
}
CTile CNativeTileLayer::ForRender(unsigned X,unsigned Y) const
{
	CTile Tile={};if(!m_pRows || X>=m_Width || Y>=m_Height) return Tile;
	unsigned Lo=m_pRows[Y],Hi=m_pRows[Y+1];
	while(Lo<Hi) { unsigned Mid=Lo+(Hi-Lo)/2;if(m_pRuns[Mid].m_End<=X) Lo=Mid+1;else Hi=Mid; }
	if(Lo>=m_pRows[Y+1]) return Tile;
	Tile=m_pRuns[Lo].m_Tile;Tile.m_Skip=0;
	if(!Tile.m_Index) { unsigned Skip=m_pRuns[Lo].m_End-X-1;Tile.m_Skip=Skip>255?255:Skip; }
	return Tile;
}
void CNativeTileLayer::Expand(CTile *pTiles) const
{
	for(unsigned y=0;y<m_Height;y++)
	{
		unsigned X=0;
		for(unsigned r=m_pRows[y];r<m_pRows[y+1];r++)
			while(X<m_pRuns[r].m_End) pTiles[y*m_Width+X++]=m_pRuns[r].m_Tile;
	}
}
size_t CNativeTileLayer::Bytes() const { return (m_Height+1)*sizeof(unsigned)+m_RunCount*sizeof(CRun); }
void CNativeTileStore::Reset()
{
	while(m_pFirst) { CNode *pNext=m_pFirst->m_pNext;delete m_pFirst;m_pFirst=pNext; }
}
const CNativeTileLayer *CNativeTileStore::Find(int Data) const
{
	for(CNode *p=m_pFirst;p;p=p->m_pNext) if(p->m_Data==Data) return &p->m_Layer;
	return 0;
}
void CNativeTileStore::Compact(CDataFileReader &Reader,int Data,const CTile *pTiles,int Width,int Height)
{
	if(Reader.GetDataSize(Data)!=(int64)Width*Height*4) return;
	if(Find(Data)) { Reader.UnloadData(Data);return; }
	CNode *p=new(std::nothrow) CNode;
	if(!p) return;
	if(!p->m_Layer.Build(pTiles,Width,Height)) { delete p;return; }
	p->m_Data=Data;p->m_pNext=m_pFirst;m_pFirst=p;
	Reader.UnloadData(Data);
}
size_t CNativeTileStore::Bytes() const
{
	size_t Bytes=0;for(CNode *p=m_pFirst;p;p=p->m_pNext) Bytes+=p->m_Layer.Bytes()+sizeof(CNode);return Bytes;
}
size_t CNativeTileStore::DenseBytes() const
{
	size_t Bytes=0;for(CNode *p=m_pFirst;p;p=p->m_pNext) Bytes+=(size_t)p->m_Layer.Count()*4;return Bytes;
}
