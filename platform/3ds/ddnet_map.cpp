#include "ddnet_map.h"
#include "ddnet_compat.h"
#include <base/system.h>
#include <base/math.h>
#include <engine/graphics.h>
#include <engine/textrender.h>
#include <engine/storage.h>
#include <engine/shared/datafile.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include <stdio.h>

namespace
{
bool Error(char *pError,int Size,const char *pMessage)
{
	str_copy(pError,pMessage,Size);dbg_msg("3ds/ddnet","map rejected: %s",pError);return false;
}
bool GameTileSupported(int Index)
{
	return Index<=3 || Index==6 || Index==9 || (Index>=11 && Index<=13) || Index==21 || Index==22 || (Index>=33 && Index<=62) || Index==64 || Index==88 || Index==90 || Index==104 || Index==106 || Index==107 || Index>=190;
}
bool SpecialTile(int Index) { return Index>3 && Index<ENTITY_OFFSET; }
bool FrontTileSupported(int Index)
{
	// Through-cut affects hook traces only, not body/projectile collision.
	// Freeze/unfreeze and race triggers are authoritative server transitions.
	return Index==0 || Index==2 || Index==5 || Index==6 || Index==9 || (Index>=11 && Index<=13) || (Index>=19 && Index<=22) || (Index>=33 && Index<=62) || Index==64 || Index==90 || Index==91 || Index==104 || Index==106 || Index==107 || Index>=ENTITY_OFFSET;
}
}

CNativeDDMapInfo::CNativeDDMapInfo() : m_Detected(false),m_Width(0),m_Height(0),m_TeleItem(-1),m_FrontItem(-1),m_SwitchItem(-1),m_SpeedItem(-1),m_SwitchCount(0),m_SpeedCount(0),m_pSwitch(0),m_pSpeed(0),m_pFront(0),m_pGame(0),m_pTele(0),m_pTeleView(0) {}
CNativeDDMapInfo::~CNativeDDMapInfo() { Reset(); }
bool NativeDDMapPreflight(CDataFileReader &Reader,char *pError,int ErrorSize)
{
	if(!NativeDDRequested()) return true;
	int Start,Num,TeleCount=0,FrontCount=0,SwitchCount=0,SpeedCount=0;Reader.GetType(MAPITEMTYPE_LAYER,&Start,&Num);
	for(int i=0;i<Num;i++)
	{
		int Size=Reader.GetItemSize(Start+i);
		if(Size<(int)sizeof(CMapItemLayer)) return Error(pError,ErrorSize,"Truncated map layer");
		const CMapItemLayer *pLayer=(const CMapItemLayer *)Reader.GetItem(Start+i,0,0);
		if(pLayer->m_Type!=LAYERTYPE_TILES && pLayer->m_Type!=LAYERTYPE_QUADS)
			return Error(pError,ErrorSize,"Unsupported DDNet layer (sound/extended layer support is not implemented)");
		if(pLayer->m_Type!=LAYERTYPE_TILES) continue;
		if(Size<60) return Error(pError,ErrorSize,"Truncated tilemap layer");
		const CMapItemLayerTilemap *pTiles=(const CMapItemLayerTilemap *)pLayer;
		int Extra=pTiles->m_Flags&~1;
		if(!Extra) continue;
		if(Extra!=2 && Extra!=8 && Extra!=16 && Extra!=4)
		{
			str_format(pError,ErrorSize,"DDNet layer %d flags=%d (%s%s%s%s): not supported yet",i,Extra,
				Extra&8?"front ":"",Extra&4?"speedup ":"",Extra&16?"switch ":"",Extra&32?"tune":"");
			dbg_msg("3ds/ddnet","map rejected: %s",pError);return false;
		}
		if(Extra==2 && ++TeleCount>1) return Error(pError,ErrorSize,"Multiple DDNet tele layers are not supported yet");
		if(Extra==8 && ++FrontCount>1) return Error(pError,ErrorSize,"Multiple DDNet front layers are not supported yet");
		if(Extra==16 && ++SwitchCount>1) return Error(pError,ErrorSize,"Multiple DDNet switch layers are not supported yet");
		if(Extra==4 && ++SpeedCount>1) return Error(pError,ErrorSize,"Multiple DDNet speedup layers are not supported yet");
		int Field=Extra==8?2:Extra==16?3:Extra==4?1:0;
		int Offset=(pTiles->m_Version<=2?60:72)+Field*4;
		if(Size<Offset+4) return Error(pError,ErrorSize,"Truncated DDNet extra layer item");
		int Data=*(const int *)((const unsigned char *)pTiles+Offset);
		int64 Count=(int64)pTiles->m_Width*pTiles->m_Height;
		if(pTiles->m_Width<=0 || pTiles->m_Height<=0 || Count>INT_MAX/4 ||
			Data<0 || Data>=Reader.NumData() || Reader.GetDataSize(Data)!=Count*(Extra==4?6:(Extra==8 || Extra==16)?4:2))
			return Error(pError,ErrorSize,Extra==8?"Invalid DDNet front block size or index":Extra==2?"Invalid DDNet tele block size or index":Extra==4?"Invalid DDNet speedup block size or index":"Invalid DDNet switch block size or index");
	}
	return true;
}
void CNativeDDMapInfo::Reset()
{
	free(m_pTele);free(m_pTeleView);
	free(m_pSwitch);free(m_pSpeed);m_pSwitch=m_pSpeed=0;m_SwitchItem=m_SpeedItem=-1;m_SwitchCount=m_SpeedCount=0;
	m_pGame=0;m_pTele=0;m_pTeleView=0;m_Detected=false;m_Width=m_Height=0;m_TeleItem=-1;
	m_pFront=0;m_FrontItem=-1;
}
const CNativeDDCell *CNativeDDMapInfo::FindExtra(bool Speed,int Index) const
{
	const CNativeDDCell *p=Speed?m_pSpeed:m_pSwitch;
	int Lo=0,Hi=Speed?m_SpeedCount:m_SwitchCount;
	while(Lo<Hi) { int Mid=Lo+(Hi-Lo)/2;if(p[Mid].m_Index<Index) Lo=Mid+1;else Hi=Mid; }
	return Lo<(Speed?m_SpeedCount:m_SwitchCount) && p[Lo].m_Index==Index?&p[Lo]:0;
}

bool CNativeDDMapInfo::Prepare(CDataFileReader &Reader,char *pError,int ErrorSize)
{
	Reset();int Start,Num;Reader.GetType(MAPITEMTYPE_LAYER,&Start,&Num);
	if(!NativeDDMapPreflight(Reader,pError,ErrorSize)) return false;
	// Opt-in only: do not reinterpret or restrict custom vanilla 0.7 maps.
	if(!NativeDDRequested()) return true;
	CMapItemLayerTilemap *pGame=0;
	for(int i=0;i<Num;i++)
	{
		if(Reader.GetItemSize(Start+i)<(int)sizeof(CMapItemLayer)) continue;
		CMapItemLayer *pLayer=(CMapItemLayer *)Reader.GetItem(Start+i,0,0);
		if(pLayer->m_Type!=LAYERTYPE_TILES && pLayer->m_Type!=LAYERTYPE_QUADS) { m_Detected=true;continue; }
		if(pLayer->m_Type!=LAYERTYPE_TILES || Reader.GetItemSize(Start+i)<60) continue;
		CMapItemLayerTilemap *pTiles=(CMapItemLayerTilemap *)pLayer;
		if(pTiles->m_Flags&1) pGame=pTiles;
		if(pTiles->m_Flags&~1) m_Detected=true;
	}
	if(!pGame) return true; // The common preflight reports missing game layers.
	m_Width=pGame->m_Width;m_Height=pGame->m_Height;
	int64 Count64=(int64)m_Width*m_Height;
	if(Count64<=0 || Count64>INT_MAX/4) return Error(pError,ErrorSize,"Invalid DDNet map dimensions");
	int Count=(int)Count64;
	const CTile *pGameData=(const CTile *)Reader.GetData(pGame->m_Data);
	if(!pGameData) return Error(pError,ErrorSize,"Cannot read game tile data");
	for(int i=0;i<Count;i++)
		if(pGameData[i].m_Index>3 && pGameData[i].m_Index<ENTITY_OFFSET) m_Detected=true;
	if(!m_Detected) return true;
	for(int i=0;i<Count;i++)
		if(!GameTileSupported(pGameData[i].m_Index))
		{
			str_format(pError,ErrorSize,"DDNet tile %d is not supported by this experimental build",pGameData[i].m_Index);return false;
		}
	m_pGame=pGameData;
	for(int i=0;i<Num;i++)
	{
		int Item=Start+i,Size=Reader.GetItemSize(Item);
		if(Size<(int)sizeof(CMapItemLayer)) continue;
		CMapItemLayer *pLayer=(CMapItemLayer *)Reader.GetItem(Item,0,0);
		if(pLayer->m_Type!=LAYERTYPE_TILES && pLayer->m_Type!=LAYERTYPE_QUADS)
			return Error(pError,ErrorSize,"Unsupported DDNet layer (sound/extended layer support is not implemented)");
		if(pLayer->m_Type!=LAYERTYPE_TILES || Size<60) continue;
		CMapItemLayerTilemap *pTiles=(CMapItemLayerTilemap *)pLayer;
		int Extra=pTiles->m_Flags&~1;
		if(!Extra) continue;
		if(Extra==4 || Extra==16)
		{
			if(pTiles->m_Width!=m_Width || pTiles->m_Height!=m_Height) return Error(pError,ErrorSize,"DDNet extra/game dimensions differ");
			int Stride=Extra==4?6:4,Field=Extra==4?1:3;
			int Offset=(pTiles->m_Version<=2?60:72)+Field*4;
			int Data=*(const int *)((const unsigned char *)pTiles+Offset);
			if(Data==pGame->m_Data) return Error(pError,ErrorSize,"DDNet extra/game blocks overlap");
			const unsigned char *pRaw=(const unsigned char *)Reader.GetData(Data);
			if(!pRaw) return Error(pError,ErrorSize,Reader.ErrorString());
			int Used=0;unsigned char aZero[6]={};
			for(int n=0;n<Count;n++)
			{
				int Type=pRaw[n*Stride+(Extra==4?2:1)];
				if((Extra==4 && Type!=0 && Type!=28 && Type!=29) || (Extra==16 && Type!=0 && Type!=7 && Type!=79 && Type!=95))
				{
					str_format(pError,ErrorSize,"DDNet %s tile %d is not supported yet",Extra==4?"speedup":"switch",Type);return false;
				}
				if(mem_comp(pRaw+n*Stride,aZero,Stride)) Used++;
			}
			CNativeDDCell *pCells=Used?(CNativeDDCell *)calloc(Used,sizeof(CNativeDDCell)):0;
			if(Used && !pCells) return Error(pError,ErrorSize,"Not enough RAM for sparse DDNet extra cells");
			int Out=0;
			for(int n=0;n<Count;n++) if(mem_comp(pRaw+n*Stride,aZero,Stride))
			{
				pCells[Out].m_Index=n;mem_copy(pCells[Out++].m_aData,pRaw+n*Stride,Stride);
			}
			if(Extra==4) { m_pSpeed=pCells;m_SpeedCount=Used;m_SpeedItem=Item; }
			else { m_pSwitch=pCells;m_SwitchCount=Used;m_SwitchItem=Item; }
			Reader.UnloadData(Data);continue;
		}
		if(Extra==8)
		{
			if(pTiles->m_Width!=m_Width || pTiles->m_Height!=m_Height)
				return Error(pError,ErrorSize,"DDNet front/game dimensions differ");
			int Offset=(pTiles->m_Version<=2?60:72)+8;
			int Data=*(const int *)((const unsigned char *)pTiles+Offset);
			if(Data==pGame->m_Data) return Error(pError,ErrorSize,"DDNet front/game blocks overlap");
			const CTile *pFront=(const CTile *)Reader.GetData(Data);
			if(!pFront) return Error(pError,ErrorSize,Reader.ErrorString());
			for(int n=0;n<Count;n++) if(!FrontTileSupported(pFront[n].m_Index))
			{
				str_format(pError,ErrorSize,"DDNet front tile %d is not supported yet",pFront[n].m_Index);return false;
			}
			m_pFront=pFront;m_FrontItem=Item;continue;
		}
		if(Extra!=2) return Error(pError,ErrorSize,"DDNet front/speedup/switch/tune layers are not supported yet");
		if(m_TeleItem!=-1) return Error(pError,ErrorSize,"Multiple DDNet tele layers are not supported yet");
		if(pTiles->m_Width!=m_Width || pTiles->m_Height!=m_Height)
			return Error(pError,ErrorSize,"DDNet tele/game dimensions differ");
		// v2 legacy extras follow the 60-byte prefix, v3 after its name.
		int Offset=pTiles->m_Version<=2?60:72;
		if(Size<Offset+4) return Error(pError,ErrorSize,"Truncated DDNet tele layer item");
		int Data=*(int *)((unsigned char *)pTiles+Offset);
		if(Data<0 || Data>=Reader.NumData() || Reader.GetDataSize(Data)!=Count*2)
			return Error(pError,ErrorSize,"Invalid DDNet tele block size or index");
		const unsigned char *pRaw=(const unsigned char *)Reader.GetData(Data);
		if(!pRaw) return Error(pError,ErrorSize,Reader.ErrorString()[0]?Reader.ErrorString():"Cannot read DDNet tele data");
		m_pTele=(unsigned char *)malloc(Count*2);m_pTeleView=(CTile *)calloc(Count,sizeof(CTile));
		if(!m_pTele || !m_pTeleView) return Error(pError,ErrorSize,"Not enough RAM for DDNet tele data");
		mem_copy(m_pTele,pRaw,Count*2);m_TeleItem=Item;
		bool aIn[256]={},aOut[256]={};
		for(int n=0;n<Count;n++)
		{
			int Number=pRaw[n*2],Type=pRaw[n*2+1];
			if(Type!=0 && Type!=10 && Type!=26 && Type!=27 && Type!=29 && Type!=30 && Type!=31 && Type!=63)
				return Error(pError,ErrorSize,"Unsupported DDNet tele type (hook/weapon teleports are not supported)");
			if(Type && Type!=31 && Type!=63 && !Number) return Error(pError,ErrorSize,"DDNet tele has zero channel number");
			if(Type==26 || Type==10) aIn[Number]=true;
			if(Type==27) aOut[Number]=true;
			m_pTeleView[n].m_Index=Type;
		}
		for(int n=1;n<256;n++) if(aIn[n] && !aOut[n]) return Error(pError,ErrorSize,"DDNet tele channel has no exit");
		Reader.UnloadData(Data); // The owned raw copy/view are sufficient; do not retain a second dense raw block.
	}
	dbg_msg("3ds/ddnet","map compatibility: %dx%d game preserved, tele=%d front=%d switch cells=%d speedup cells=%d; standard prediction follows cl_predict",m_Width,m_Height,m_TeleItem>=0,m_FrontItem>=0,m_SwitchCount,m_SpeedCount);
	return true;
}

namespace
{
IGraphics *s_pDDGraphics=0;IGraphics::CTextureHandle s_DDTexture;
bool ShowDiagnosticEntities()
{
	static bool Checked=false,Enabled=false;
	if(!Checked)
	{
		Checked=true;FILE *p=fopen("ddnet-entities","rb");Enabled=p!=NULL;if(p) fclose(p);
		dbg_msg("3ds/ddnet","diagnostic entities overlay=%d; author map artwork is unchanged",Enabled);
	}
	return Enabled;
}
}
bool NativeDDOverlayReady(IGraphics *pGraphics)
{
	if(!ShowDiagnosticEntities()) return true; // No diagnostic texture is needed in ordinary play.
	if(s_pDDGraphics!=pGraphics || !s_DDTexture.IsValid())
	{
		s_pDDGraphics=pGraphics;s_DDTexture=pGraphics->LoadTexture("native/ddnet-entities.png",IStorage::TYPE_ALL,CImageInfo::FORMAT_AUTO,IGraphics::TEXLOAD_ARRAY_256);
	}
	return s_DDTexture.IsValid();
}
bool NativeDDRenderLayer(IGraphics *pGraphics,ITextRender *pText,const CNativeDDMapInfo *pMap,int ItemIndex,bool GameLayer)
{
	if(!NativeDDActive() || !pMap || !pMap->m_Detected) return false;
	bool Speed=ItemIndex==pMap->m_SpeedItem,Switch=ItemIndex==pMap->m_SwitchItem;
	const CTile *pTiles=GameLayer?pMap->m_pGame:(ItemIndex==pMap->m_TeleItem?pMap->m_pTeleView:ItemIndex==pMap->m_FrontItem?pMap->m_pFront:0);
	if(!pTiles && !Speed && !Switch) return false;
	// Recognize/consume special data layers even when their diagnostic drawing
	// is disabled. Returning false here would render raw tele/switch data as art.
	// Collision/server mechanisms are independent of this presentation choice.
	if(!ShowDiagnosticEntities()) return true;
	if(!NativeDDOverlayReady(pGraphics)) return true;
	float X0,Y0,X1,Y1;pGraphics->GetScreen(&X0,&Y0,&X1,&Y1);
	int FirstX=max(0,(int)floorf(X0/32)),LastX=min(pMap->m_Width-1,(int)floorf(X1/32));
	int FirstY=max(0,(int)floorf(Y0/32)),LastY=min(pMap->m_Height-1,(int)floorf(Y1/32));
	pGraphics->TextureSet(s_DDTexture);pGraphics->BlendNormal();pGraphics->QuadsBegin();pGraphics->SetColor(.75f,.75f,.75f,.75f);
	for(int y=FirstY;y<=LastY;y++) for(int x=FirstX;x<=LastX;x++)
	{
		CTile Tile={};
		if(Speed || Switch)
		{
			const CNativeDDCell *pCell=pMap->FindExtra(Speed,y*pMap->m_Width+x);
			if(pCell) Tile.m_Index=Speed?(pCell->m_aData[2]?28:0):pCell->m_aData[1];
		}
		else Tile=pTiles[y*pMap->m_Width+x];
		int Index=Tile.m_Index;
		if(!Index || (GameLayer && !SpecialTile(Index))) continue;
		float U[4]={0,1,1,0},V[4]={0,0,1,1};
		for(int c=0;c<4;c++) { if(Tile.m_Flags&1) U[c]=1-U[c];if(Tile.m_Flags&2) V[c]=1-V[c]; }
		if(Tile.m_Flags&8) { float A=U[3],B=V[3];for(int c=3;c>0;c--) { U[c]=U[c-1];V[c]=V[c-1]; }U[0]=A;V[0]=B; }
		pGraphics->QuadsSetSubsetFree(U[0],V[0],U[1],V[1],U[2],V[2],U[3],V[3],Index);
		IGraphics::CQuadItem Quad(x*32,y*32,32,32);pGraphics->QuadsDrawTL(&Quad,1);
	}
	pGraphics->QuadsEnd();
	if(Speed)
	{
		pGraphics->TextureClear();pGraphics->LinesBegin();pGraphics->SetColor(1,1,1,1);
		for(int n=0;n<pMap->m_SpeedCount;n++)
		{
			const CNativeDDCell &Cell=pMap->m_pSpeed[n];int X=Cell.m_Index%pMap->m_Width,Y=Cell.m_Index/pMap->m_Width;
			if(X<FirstX || X>LastX || Y<FirstY || Y>LastY || !Cell.m_aData[2]) continue;
			short Angle;mem_copy(&Angle,Cell.m_aData+4,2);float A=Angle*pi/180.f;
			IGraphics::CLineItem Line(X*32+16,Y*32+16,X*32+16+cosf(A)*12,Y*32+16+sinf(A)*12);pGraphics->LinesDraw(&Line,1);
		}
		pGraphics->LinesEnd();
	}
	if(Switch)
	{
		pText->TextColor(1,1,1,1);
		for(int n=0;n<pMap->m_SwitchCount;n++)
		{
			const CNativeDDCell &Cell=pMap->m_pSwitch[n];int X=Cell.m_Index%pMap->m_Width,Y=Cell.m_Index/pMap->m_Width;
			if(X<FirstX || X>LastX || Y<FirstY || Y>LastY || !Cell.m_aData[1]) continue;
			char aLabel[24];
			if(Cell.m_aData[1]==7) str_format(aLabel,sizeof(aLabel),"%d",Cell.m_aData[3]==255?-1:Cell.m_aData[3]);
			else str_format(aLabel,sizeof(aLabel),"%d:%02d",Cell.m_aData[3],Cell.m_aData[0]);
			pText->Text(0,X*32+2,Y*32+8,12,aLabel,31,false);
		}
	}
	if(!GameLayer && ItemIndex==pMap->m_TeleItem)
	{
		pText->TextColor(1,1,1,1);
		for(int y=FirstY;y<=LastY;y++) for(int x=FirstX;x<=LastX;x++)
		{
			int Pos=(y*pMap->m_Width+x)*2;
			if(!pMap->m_pTele[Pos+1]) continue;
			char aNumber[8];str_format(aNumber,sizeof(aNumber),"%d",pMap->m_pTele[Pos]);
			pText->Text(0,x*32+3,y*32+8,14,aNumber,30,false);
		}
	}
	return true;
}
