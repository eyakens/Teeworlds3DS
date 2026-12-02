/* Native resource validation around the original Teeworlds map format.
 * No layers are dropped and no collision tiles are substituted on failure. */
#include "map_validation.h"
#include "platform.h"
#include "compact_tiles.h"
#include <base/system.h>
#include <engine/shared/datafile.h>
#include <engine/graphics.h>
#include <game/mapitems.h>
#include <limits.h>
#include <string.h>

namespace
{
bool Fail(char *pError,int Size,const char *pMessage)
{
	str_copy(pError,pMessage,Size);dbg_msg("3ds/map","map rejected: %s",pError);return false;
}
bool DataFailure(CDataFileReader &Reader,char *pError,int Size,int Layer)
{
	str_format(pError,Size,"Map layer %d: %s",Layer,Reader.ErrorString()[0]?Reader.ErrorString():"cannot load map data");
	dbg_msg("3ds/map","map rejected: %s",pError);return false;
}
bool CompactEligible(CDataFileReader &Reader,int Data,int64 Count,int Start,int Num)
{
	// Mutable collision and raw DD physics blocks must remain dense/independent.
	int ImageStart,ImageNum;Reader.GetType(MAPITEMTYPE_IMAGE,&ImageStart,&ImageNum);
	for(int i=0;i<ImageNum;i++) if(Reader.GetItemSize(ImageStart+i)>=24)
	{
		const CMapItemImage *pImage=(const CMapItemImage *)Reader.GetItem(ImageStart+i,0,0);
		if(pImage->m_ImageData==Data || pImage->m_ImageName==Data) return false;
	}
	for(int i=0;i<Num;i++)
	{
		if(Reader.GetItemSize(Start+i)>=28)
		{
			const CMapItemLayerQuads *pQ=(const CMapItemLayerQuads *)Reader.GetItem(Start+i,0,0);
			if(pQ->m_Layer.m_Type==LAYERTYPE_QUADS && pQ->m_Data==Data) return false;
		}
		if(Reader.GetItemSize(Start+i)<60) continue;
		const CMapItemLayerTilemap *p=(const CMapItemLayerTilemap *)Reader.GetItem(Start+i,0,0);
		if(p->m_Layer.m_Type!=LAYERTYPE_TILES) continue;
		if(p->m_Data==Data && ((p->m_Flags&1) || (int64)p->m_Width*p->m_Height!=Count)) return false;
		if(p->m_Flags&~1)
		{
			int Offset=p->m_Version<=2?60:72;
			for(int n=0;n<5;n++)
				if(Reader.GetItemSize(Start+i)>=Offset+(n+1)*4 && *(const int *)((const char *)p+Offset+n*4)==Data) return false;
		}
	}
	return true;
}
}

bool NativePrepareMap(CDataFileReader &Reader,char *pError,int ErrorSize,CNativeTileStore *pTileStore)
{
	pError[0]=0;
	int VersionStart,VersionCount;
	Reader.GetType(MAPITEMTYPE_VERSION,&VersionStart,&VersionCount);
	if(VersionCount!=1 || Reader.GetItemSize(VersionStart)<(int)sizeof(CMapItemVersion))
		return Fail(pError,ErrorSize,"Invalid map version item");
	const CMapItemVersion *pVersion=(const CMapItemVersion *)Reader.GetItem(VersionStart,0,0);
	if(!pVersion || pVersion->m_Version!=CMapItemVersion::CURRENT_VERSION)
		return Fail(pError,ErrorSize,"Unsupported map version");
	int ImageStart,ImageCount;Reader.GetType(MAPITEMTYPE_IMAGE,&ImageStart,&ImageCount);
	if(ImageCount>64) return Fail(pError,ErrorSize,"Map has more than 64 images");
	for(int i=0;i<ImageCount;i++)
	{
		int Size=Reader.GetItemSize(ImageStart+i);
		if(Size<24) return Fail(pError,ErrorSize,"Truncated map image item");
		const CMapItemImage *p=(const CMapItemImage *)Reader.GetItem(ImageStart+i,0,0);
		if(p->m_Version<1 || (p->m_Version>1 && Size<28)) return Fail(pError,ErrorSize,"Invalid map image version/format item");
		bool Embedded=!p->m_External && (p->m_Version==1 || p->m_Format==CImageInfo::FORMAT_RGB || p->m_Format==CImageInfo::FORMAT_RGBA);
		if(!Embedded || p->m_ImageName!=-1)
		{
			if(p->m_ImageName<0 || p->m_ImageName>=Reader.NumData() || Reader.GetDataSize(p->m_ImageName)<1 || Reader.GetDataSize(p->m_ImageName)>IO_MAX_PATH_LENGTH)
				return Fail(pError,ErrorSize,"Invalid map image name block");
			const char *pName=(const char *)Reader.GetData(p->m_ImageName);
			if(!pName || !memchr(pName,0,Reader.GetDataSize(p->m_ImageName))) return Fail(pError,ErrorSize,"Invalid/unterminated map image name");
		}
		if(Embedded)
		{
			int Bpp=p->m_Version==1 || p->m_Format==CImageInfo::FORMAT_RGBA?4:3;
			if(p->m_Width<=0 || p->m_Height<=0 || p->m_Width>4096 || p->m_Height>4096 || p->m_ImageData<0 || p->m_ImageData>=Reader.NumData() ||
				Reader.GetDataSize(p->m_ImageData)!=(int64)p->m_Width*p->m_Height*Bpp)
				return Fail(pError,ErrorSize,"Invalid embedded image dimensions/data size");
		}
	}

	int GroupsStart,GroupsCount,LayersStart,LayersCount;
	Reader.GetType(MAPITEMTYPE_GROUP,&GroupsStart,&GroupsCount);
	Reader.GetType(MAPITEMTYPE_LAYER,&LayersStart,&LayersCount);
	bool HasGameLayer=false;
	int64 LayerBytes=0;
	// Validate all metadata first. In particular, a broken late layer must not
	// force us to allocate every preceding art layer just to report its error.
	for(int Pass=0;Pass<2;Pass++)
	{
	for(int g=0;g<GroupsCount;g++)
	{
		int GroupIndex=GroupsStart+g;
		if(Reader.GetItemSize(GroupIndex)<(int)sizeof(CMapItemGroup_v1))
			return Fail(pError,ErrorSize,"Truncated map group");
		const CMapItemGroup *pGroup=(const CMapItemGroup *)Reader.GetItem(GroupIndex,0,0);
		int RequiredGroupSize=pGroup->m_Version>=3?(int)sizeof(CMapItemGroup):pGroup->m_Version>=2?48:(int)sizeof(CMapItemGroup_v1);
		if(Reader.GetItemSize(GroupIndex)<RequiredGroupSize || pGroup->m_StartLayer<0 || pGroup->m_NumLayers<0 ||
			(int64)pGroup->m_StartLayer+pGroup->m_NumLayers>LayersCount)
			return Fail(pError,ErrorSize,"Invalid map group/layer range");
		for(int l=0;l<pGroup->m_NumLayers;l++)
		{
			int LayerIndex=LayersStart+pGroup->m_StartLayer+l;
			if(Reader.GetItemSize(LayerIndex)<(int)sizeof(CMapItemLayer))
				return Fail(pError,ErrorSize,"Truncated map layer");
			CMapItemLayer *pLayer=(CMapItemLayer *)Reader.GetItem(LayerIndex,0,0);
			NativeNetworkPoll();
			if(pLayer->m_Type==LAYERTYPE_TILES)
			{
				// The common v2/v3/v4 tilemap prefix occupies 60 bytes.
				if(Reader.GetItemSize(LayerIndex)<60) return Fail(pError,ErrorSize,"Truncated tilemap layer");
				CMapItemLayerTilemap *pTiles=(CMapItemLayerTilemap *)pLayer;
				if(pTiles->m_Image < -1 || pTiles->m_Image>=ImageCount) return Fail(pError,ErrorSize,"Invalid tile layer image index");
				if(pTiles->m_Width<=0 || pTiles->m_Height<=0 || pTiles->m_Version<1 || pTiles->m_Version>4)
					return Fail(pError,ErrorSize,"Unsupported tilemap dimensions or version");
				int64 Count=(int64)pTiles->m_Width*pTiles->m_Height;
				if(Count>INT_MAX/(int)sizeof(CTile) || pTiles->m_Data<0 || pTiles->m_Data>=Reader.NumData())
					return Fail(pError,ErrorSize,"Invalid tilemap data index or dimensions");
				int64 Bytes=Count*(int)sizeof(CTile);
				if(Pass==1 && pTileStore && pTileStore->Find(pTiles->m_Data))
				{
					if(pTileStore->Find(pTiles->m_Data)->Count()!=Count) return Fail(pError,ErrorSize,"Shared tile block dimensions differ");
					pTiles->m_Version=3;continue;
				}
				int DataSize=Reader.GetDataSize(pTiles->m_Data);
				if(DataSize<=0 || DataSize%(int)sizeof(CTile) || (pTiles->m_Version<=3 && DataSize<Bytes))
					return Fail(pError,ErrorSize,"Tilemap data is shorter than its dimensions");
				HasGameLayer|=(pTiles->m_Flags&TILESLAYERFLAG_GAME)!=0;
				if(Pass==0) { LayerBytes+=pTiles->m_Version==4?Bytes:DataSize;continue; }
				CTile *pSaved=(CTile *)Reader.GetData(pTiles->m_Data);
				if(!pSaved) return DataFailure(Reader,pError,ErrorSize,LayerIndex);
				if(pTiles->m_Version==4)
				{
					CTile *pExpanded=(CTile *)mem_alloc((unsigned)Bytes,1);
					if(!pExpanded) return Fail(pError,ErrorSize,"Not enough RAM to expand this map's tile layers");
					int Out=0,In=0,SavedCount=DataSize/(int)sizeof(CTile);
					while(Out<Count)
					{
						if(In>=SavedCount)
						{
							mem_free(pExpanded);return Fail(pError,ErrorSize,"Truncated compressed tile layer");
						}
						for(unsigned Run=0;Run<=(unsigned)pSaved[In].m_Skip && Out<Count;Run++)
						{
							pExpanded[Out]=pSaved[In];pExpanded[Out++].m_Skip=0;
						}
						In++;
					}
					Reader.ReplaceData(pTiles->m_Data,(char *)pExpanded,(int)Bytes);
					// Mark only this in-memory item as expanded, preventing duplicate
					// group references from expanding an already expanded block again.
					pTiles->m_Version=3;
				}
				HasGameLayer|=(pTiles->m_Flags&TILESLAYERFLAG_GAME)!=0;
				if(pTileStore && CompactEligible(Reader,pTiles->m_Data,Count,LayersStart,LayersCount))
					pTileStore->Compact(Reader,pTiles->m_Data,(const CTile *)Reader.GetDataIfLoaded(pTiles->m_Data),pTiles->m_Width,pTiles->m_Height);
			}
			else if(pLayer->m_Type==LAYERTYPE_QUADS)
			{
				if(Reader.GetItemSize(LayerIndex)<28) return Fail(pError,ErrorSize,"Truncated quad layer");
				CMapItemLayerQuads *pQuads=(CMapItemLayerQuads *)pLayer;
				if(pQuads->m_Image < -1 || pQuads->m_Image>=ImageCount) return Fail(pError,ErrorSize,"Invalid quad layer image index");
				if(pQuads->m_NumQuads<0 || (int64)pQuads->m_NumQuads*sizeof(CQuad)>INT_MAX)
					return Fail(pError,ErrorSize,"Invalid map quad count");
				if(!pQuads->m_NumQuads) continue;
				if(pQuads->m_Data<0 || pQuads->m_Data>=Reader.NumData() ||
					Reader.GetDataSize(pQuads->m_Data)<(int64)pQuads->m_NumQuads*sizeof(CQuad))
					return Fail(pError,ErrorSize,"Invalid map quad data");
				if(Pass==0) { LayerBytes+=Reader.GetDataSize(pQuads->m_Data);continue; }
				if(!Reader.GetDataSwapped(pQuads->m_Data)) return DataFailure(Reader,pError,ErrorSize,LayerIndex);
			}
		}
	}
	if(!HasGameLayer) return Fail(pError,ErrorSize,"Map contains no game layer");
	if(Pass==0) dbg_msg("3ds/map","decoded tile/quad layer upper bound: %llu bytes (excludes images/DD copies)",(unsigned long long)LayerBytes);
	}
	if(pTileStore) dbg_msg("3ds/map","lossless tile rows: %lu bytes instead of %lu dense bytes",(unsigned long)pTileStore->Bytes(),(unsigned long)pTileStore->DenseBytes());
	return true;
}
