/* (c) Magnus Auvinen. See licence.txt in the root of the distribution for more information. */
/* If you are missing that file, acquire a complete release at teeworlds.com.                */
#include <base/system.h>
#include <engine/map.h>
#include <engine/storage.h>
#include <game/mapitems.h>
#include "datafile.h"
#if defined(CONF_PLATFORM_3DS)
#include "map_validation.h"
#include "ddnet_map.h"
#include "compact_tiles.h"
#endif

class CMap : public IEngineMap
{
	CDataFileReader m_DataFile;
#if defined(CONF_PLATFORM_3DS)
	char m_aNativeError[256]={0};
	CNativeDDMapInfo m_DDMap;
	CNativeTileStore m_Tiles;
#endif
public:
	CMap() {}

	virtual void *GetData(int Index) {
#if defined(CONF_PLATFORM_3DS)
		const CNativeTileLayer *pTiles=m_Tiles.Find(Index);
		if(pTiles && !m_DataFile.GetDataIfLoaded(Index))
		{
			CTile *pDense=(CTile *)mem_alloc(pTiles->Count()*sizeof(CTile),1);
			if(!pDense) { dbg_msg("3ds/map","Not enough RAM for dense tile compatibility access");return 0; }
			pTiles->Expand(pDense);m_DataFile.ReplaceData(Index,(char *)pDense,pTiles->Count()*sizeof(CTile));
		}
#endif
		return m_DataFile.GetData(Index);
	}
	virtual void *GetDataSwapped(int Index) {
#if defined(CONF_PLATFORM_3DS)
		return GetData(Index); // Native ARM is little endian.
#else
		return m_DataFile.GetDataSwapped(Index);
#endif
	}
	virtual const CNativeTileLayer *NativeTiles(int Index) const {
#if defined(CONF_PLATFORM_3DS)
		return m_Tiles.Find(Index);
#else
		return 0;
#endif
	}
	virtual void UnloadData(int Index) { m_DataFile.UnloadData(Index); }
	virtual bool NativeStreamData(int Index,unsigned Expected,bool (*pSink)(void *,const unsigned char *,unsigned),void *pUser)
	{
		return m_DataFile.NativeStreamData(Index,Expected,pSink,pUser);
	}
	virtual void *GetItem(int Index, int *pType, int *pID) { return m_DataFile.GetItem(Index, pType, pID); }
	virtual void GetType(int Type, int *pStart, int *pNum) { m_DataFile.GetType(Type, pStart, pNum); }
	virtual void *FindItem(int Type, int ID) { return m_DataFile.FindItem(Type, ID); }
	virtual int NumItems() { return m_DataFile.NumItems(); }

	virtual void Unload()
	{
#if defined(CONF_PLATFORM_3DS)
		m_DDMap.Reset();
		m_Tiles.Reset();
#endif
		m_DataFile.Close();
	}
	virtual const CNativeDDMapInfo *NativeDDMap() const
	{
#if defined(CONF_PLATFORM_3DS)
		return &m_DDMap;
#else
		return 0;
#endif
	}

	virtual bool Load(const char *pMapName, IStorage *pStorage)
	{
#if defined(CONF_PLATFORM_3DS)
		m_aNativeError[0]=0;
		m_DDMap.Reset();
		m_Tiles.Reset();
		m_DataFile.Close();
#endif
		if(!pStorage)
			pStorage = Kernel()->RequestInterface<IStorage>();
		if(!pStorage)
			return false;
		if(!m_DataFile.Open(pStorage, pMapName, IStorage::TYPE_ALL))
		{
#if defined(CONF_PLATFORM_3DS)
			str_copy(m_aNativeError,m_DataFile.ErrorString()[0]?m_DataFile.ErrorString():"Map not found, invalid, or out of memory",sizeof(m_aNativeError));
#endif
			return false;
		}
#if defined(CONF_PLATFORM_3DS)
		if(!NativeDDMapPreflight(m_DataFile,m_aNativeError,sizeof(m_aNativeError)) ||
			!NativePrepareMap(m_DataFile,m_aNativeError,sizeof(m_aNativeError),&m_Tiles))
		{
			m_Tiles.Reset();m_DataFile.Close();return false;
		}
		if(!m_DDMap.Prepare(m_DataFile,m_aNativeError,sizeof(m_aNativeError)))
		{
			m_DDMap.Reset();m_Tiles.Reset();m_DataFile.Close();return false;
		}
		return true;
#else
		// check version
		CMapItemVersion *pItem = (CMapItemVersion *)m_DataFile.FindItem(MAPITEMTYPE_VERSION, 0);
		if(!pItem || pItem->m_Version != CMapItemVersion::CURRENT_VERSION)
			return false;

		// replace compressed tile layers with uncompressed ones
		int GroupsStart, GroupsNum, LayersStart, LayersNum;
		m_DataFile.GetType(MAPITEMTYPE_GROUP, &GroupsStart, &GroupsNum);
		m_DataFile.GetType(MAPITEMTYPE_LAYER, &LayersStart, &LayersNum);
		for(int g = 0; g < GroupsNum; g++)
		{
			CMapItemGroup *pGroup = static_cast<CMapItemGroup *>(m_DataFile.GetItem(GroupsStart + g, 0, 0));
			for(int l = 0; l < pGroup->m_NumLayers; l++)
			{
				CMapItemLayer *pLayer = static_cast<CMapItemLayer *>(m_DataFile.GetItem(LayersStart + pGroup->m_StartLayer + l, 0, 0));

				if(pLayer->m_Type == LAYERTYPE_TILES)
				{
					CMapItemLayerTilemap *pTilemap = reinterpret_cast<CMapItemLayerTilemap *>(pLayer);
					
					if(pTilemap->m_Version > 3)
					{
						const int TilemapCount = pTilemap->m_Width * pTilemap->m_Height;
						const int TilemapSize = TilemapCount * sizeof(CTile);

						if((TilemapCount / pTilemap->m_Width != pTilemap->m_Height) || (TilemapSize / (int)sizeof(CTile) != TilemapCount))
						{
							dbg_msg("engine", "map layer too big (%d * %d * %u causes an integer overflow)", pTilemap->m_Width, pTilemap->m_Height, unsigned(sizeof(CTile)));
							return false;
						}
						CTile *pTiles = static_cast<CTile *>(mem_alloc(TilemapSize, 1));
						if(!pTiles)
							return false;

						// extract original tile data
						int i = 0;
						CTile *pSavedTiles = static_cast<CTile *>(m_DataFile.GetData(pTilemap->m_Data));
						while(i < TilemapCount)
						{
							for(unsigned Counter = 0; Counter <= pSavedTiles->m_Skip && i < TilemapCount; Counter++)
							{
								pTiles[i] = *pSavedTiles;
								pTiles[i++].m_Skip = 0;
							}

							pSavedTiles++;
						}

						m_DataFile.ReplaceData(pTilemap->m_Data, reinterpret_cast<char *>(pTiles), TilemapSize);
					}
				}
			}
			
		}
		
		return true;
#endif
	}
	virtual const char *ErrorString() const
	{
#if defined(CONF_PLATFORM_3DS)
		return m_aNativeError;
#else
		return "";
#endif
	}

	virtual bool IsLoaded()
	{
		return m_DataFile.IsOpen();
	}

	virtual SHA256_DIGEST Sha256()
	{
		return m_DataFile.Sha256();
	}

	virtual unsigned Crc()
	{
		return m_DataFile.Crc();
	}
};

extern IEngineMap *CreateEngineMap() { return new CMap; }
