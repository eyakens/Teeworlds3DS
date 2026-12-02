#ifndef NATIVE_COMPACT_TILES_H
#define NATIVE_COMPACT_TILES_H
#include <game/mapitems.h>
#include <stddef.h>

// Lossless row runs, including all four original CTile bytes. Rendering may
// ignore the runtime skip hint, but never drops a nonempty tile or tile flags.
class CNativeTileLayer
{
	struct CRun { unsigned m_End;CTile m_Tile; };
	unsigned *m_pRows;
	CRun *m_pRuns;
	unsigned m_Width,m_Height,m_RunCount;
public:
	CNativeTileLayer();
	~CNativeTileLayer();
	bool Build(const CTile *pTiles,unsigned Width,unsigned Height);
	CTile At(unsigned Index) const;
	CTile AtXY(unsigned X,unsigned Y) const;
	CTile ForRender(unsigned X,unsigned Y) const;
	void Expand(CTile *pTiles) const;
	size_t Bytes() const;
	unsigned Count() const { return m_Width*m_Height; }
	unsigned Width() const { return m_Width; }
private:
	CNativeTileLayer(const CNativeTileLayer &);
	CNativeTileLayer &operator=(const CNativeTileLayer &);
};

class CDataFileReader;
class CNativeTileStore
{
	struct CNode { int m_Data;CNativeTileLayer m_Layer;CNode *m_pNext; };
	CNode *m_pFirst;
public:
	CNativeTileStore() : m_pFirst(0) {}
	~CNativeTileStore() { Reset(); }
	void Reset();
	const CNativeTileLayer *Find(int Data) const;
	void Compact(CDataFileReader &Reader,int Data,const CTile *pTiles,int Width,int Height);
	size_t Bytes() const;
	size_t DenseBytes() const;
private:
	CNativeTileStore(const CNativeTileStore &);
	CNativeTileStore &operator=(const CNativeTileStore &);
};
#endif
