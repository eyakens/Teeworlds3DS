/* (c) Magnus Auvinen. See licence.txt in the root of the distribution for more information. */
/* If you are missing that file, acquire a complete release at teeworlds.com.                */
#ifndef ENGINE_MAP_H
#define ENGINE_MAP_H

#include <base/hash.h>
#include "kernel.h"
class CNativeDDMapInfo;
class CNativeTileLayer;

class IMap : public IInterface
{
	MACRO_INTERFACE("map", 0)
public:
	virtual void *GetData(int Index) = 0;
	virtual void *GetDataSwapped(int Index) = 0;
	virtual void UnloadData(int Index) = 0;
	virtual void *GetItem(int Index, int *Type, int *pID) = 0;
	virtual void GetType(int Type, int *pStart, int *pNum) = 0;
	virtual void *FindItem(int Type, int ID) = 0;
	virtual int NumItems() = 0;
	virtual const CNativeDDMapInfo *NativeDDMap() const { return 0; }
	virtual const CNativeTileLayer *NativeTiles(int Data) const { return 0; }
	virtual bool NativeStreamData(int Index,unsigned Expected,bool (*pSink)(void *,const unsigned char *,unsigned),void *pUser) { return false; }
};


class IEngineMap : public IMap
{
	MACRO_INTERFACE("enginemap", 0)
public:
	virtual bool Load(const char *pMapName, class IStorage *pStorage=0) = 0;
	virtual bool IsLoaded() = 0;
	virtual void Unload() = 0;
	virtual SHA256_DIGEST Sha256() = 0;
	virtual unsigned Crc() = 0;
	virtual const char *ErrorString() const { return ""; }
};

extern IEngineMap *CreateEngineMap();

#endif
