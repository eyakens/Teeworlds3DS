#ifndef TEEWORLDS_3DS_DDNET_MAP_H
#define TEEWORLDS_3DS_DDNET_MAP_H
#include <game/mapitems.h>

class CDataFileReader;
class IGraphics;
class ITextRender;
struct CNativeDDCell { int m_Index;unsigned char m_aData[6]; };
// Metadata-only rejection, before loading any compressed art/game blocks.
bool NativeDDMapPreflight(CDataFileReader &Reader,char *pError,int ErrorSize);

// Native DD collision interprets original game bytes without rewriting them.
// Sparse extras retain full cell records; no wire-format map is changed.
class CNativeDDMapInfo
{
public:
	bool m_Detected;
	int m_Width,m_Height,m_TeleItem;
	int m_FrontItem;
	int m_SwitchItem,m_SpeedItem,m_SwitchCount,m_SpeedCount;
	CNativeDDCell *m_pSwitch,*m_pSpeed;
	const CTile *m_pFront; // Reader-owned, never rewritten by vanilla collision.
	const CTile *m_pGame; // Reader-owned; native DD collision does not rewrite it.
	unsigned char *m_pTele;
	CTile *m_pTeleView;
	CNativeDDMapInfo();
	~CNativeDDMapInfo();
	void Reset();
	bool Prepare(CDataFileReader &Reader,char *pError,int ErrorSize);
	const CNativeDDCell *FindExtra(bool Speed,int Index) const;
private:
	CNativeDDMapInfo(const CNativeDDMapInfo &);
	CNativeDDMapInfo &operator=(const CNativeDDMapInfo &);
};
bool NativeDDRenderLayer(IGraphics *pGraphics,ITextRender *pText,const CNativeDDMapInfo *pMap,int ItemIndex,bool GameLayer);
bool NativeDDOverlayReady(IGraphics *pGraphics);
#endif
