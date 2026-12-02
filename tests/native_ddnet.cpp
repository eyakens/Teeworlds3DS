// Standalone developer binary. Links the exact production map/snapshot objects,
// but no game loop, renderer, network controller or test gameplay overrides.
#include <3ds.h>
#include <base/system.h>
#include <engine/storage.h>
#include <engine/map.h>
#include <engine/shared/datafile.h>
#include <game/layers.h>
#include <game/collision.h>
#include "ddnet_map.h"
#include "ddnet_compat.h"
#include "map_validation.h"
#include "map_download.h"
#include "compact_tiles.h"
#include <stdio.h>
#include <unistd.h>
#include <malloc.h>
#include <string.h>

extern "C" { u32 __stacksize__=512*1024; }
extern "C" int tw_3ds_stdout_enabled() { return 1; }
void NativeNetworkPoll() {}

class CTestMap : public IMap
{
public:
	CDataFileReader m_Reader;
	const CNativeDDMapInfo *m_pInfo=0;
	const CNativeDDMapInfo *NativeDDMap() const { return m_pInfo; }
	void *GetData(int Index) { return m_Reader.GetData(Index); }
	void *GetDataSwapped(int Index) { return m_Reader.GetDataSwapped(Index); }
	void UnloadData(int Index) { m_Reader.UnloadData(Index); }
	void *GetItem(int Index,int *pType,int *pID) { return m_Reader.GetItem(Index,pType,pID); }
	void GetType(int Type,int *pStart,int *pNum) { m_Reader.GetType(Type,pStart,pNum); }
	void *FindItem(int Type,int ID) { return m_Reader.FindItem(Type,ID); }
	int NumItems() { return m_Reader.NumItems(); }
};

static bool CheckCompactMap(IStorage *pStorage,const char *pPath,FILE *pReport)
{
	NativeDDPrepareConnect(true);NativeDDBeginConnection();
	IEngineMap *pMap=CreateEngineMap();CDataFileReader Reference;
	bool Good=pMap->Load(pPath,pStorage) && Reference.Open(pStorage,pPath,IStorage::TYPE_ALL);
	unsigned long Dense=0,Compact=0;int Compared=0;
	if(Good)
	{
		int Start,Num;Reference.GetType(MAPITEMTYPE_LAYER,&Start,&Num);
		bool *pSeen=(bool *)calloc(Reference.NumData(),sizeof(bool));
		Good=pSeen!=0;
		for(int n=0;n<Num && Good;n++)
		{
			if(Reference.GetItemSize(Start+n)<60) continue;
			const CMapItemLayerTilemap *p=(const CMapItemLayerTilemap *)Reference.GetItem(Start+n,0,0);
			if(p->m_Layer.m_Type!=LAYERTYPE_TILES) continue;
			if(p->m_Flags==4 || p->m_Flags==16)
			{
				int Stride=p->m_Flags==4?6:4,Field=p->m_Flags==4?1:3;
				int Data=*(const int *)((const char *)p+(p->m_Version<=2?60:72)+Field*4);
				const unsigned char *pOriginal=(const unsigned char *)Reference.GetData(Data);
				unsigned char aZero[6]={};const CNativeDDMapInfo *pInfo=pMap->NativeDDMap();
				if(!pOriginal || !pInfo) { Good=false;break; }
				for(int i=0;i<p->m_Width*p->m_Height;i++)
				{
					const CNativeDDCell *pCell=pInfo->FindExtra(p->m_Flags==4,i);
					if(mem_comp(pCell?pCell->m_aData:aZero,pOriginal+i*Stride,Stride)) { Good=false;break; }
				}
				Reference.UnloadData(Data);
			}
			if(p->m_Data<0 || p->m_Data>=Reference.NumData()) { Good=false;break; }
			if(pSeen[p->m_Data]) continue;
			pSeen[p->m_Data]=true;
			const CNativeTileLayer *pCompact=pMap->NativeTiles(p->m_Data);if(!pCompact) continue;
			const CTile *pRaw=(const CTile *)Reference.GetData(p->m_Data);if(!pRaw) { Good=false;break; }
			CTile *pExpanded=0;
			if(p->m_Version==4)
			{
				pExpanded=(CTile *)malloc(pCompact->Count()*4);if(!pExpanded) { Good=false;break; }
				unsigned Out=0,In=0;
				while(Out<pCompact->Count())
				{
					for(unsigned r=0;r<=(unsigned)pRaw[In].m_Skip && Out<pCompact->Count();r++) { pExpanded[Out]=pRaw[In];pExpanded[Out++].m_Skip=0; }
					In++;
				}
				pRaw=pExpanded;
			}
			for(unsigned i=0;i<pCompact->Count();i++)
			{
				CTile Tile=pCompact->At(i);if(mem_comp(&Tile,pRaw+i,4)) { Good=false;break; }
			}
			if(!Compared)
			{
				const void *pDense=pMap->GetData(p->m_Data);
				Good=Good && pDense && mem_comp(pDense,pRaw,pCompact->Count()*4)==0;
				pMap->UnloadData(p->m_Data);
			}
			Dense+=pCompact->Count()*4;Compact+=pCompact->Bytes();Compared++;
			free(pExpanded);Reference.UnloadData(p->m_Data);
		}
		free(pSeen);
	}
	Good=Good && Compared>0 && Dense>Compact*4;
	fprintf(pReport,"%s all-four-art-bytes %s compact=%lu dense=%lu blocks=%d %s\n",Good?"PASS":"FAIL",pPath,Compact,Dense,Compared,pMap->ErrorString());fflush(pReport);
	pMap->Unload();delete pMap;return Good;
}

int main()
{
	gfxInitDefault();consoleInit(GFX_BOTTOM,0);chdir("/3ds/teeworlds");
	const char *apArgs[]={"/3ds/teeworlds/teeworlds.3dsx"};
	IStorage *pStorage=CreateStorage("Teeworlds",IStorage::STORAGETYPE_CLIENT,1,apArgs);
	FILE *pReport=fopen("user/ddnet-map-validation-results.txt","w");
	if(!pStorage || !pReport) return 1;
	int Failures=0;
	bool SnapshotGood=NativeSnapshotSelfTest();
	fprintf(pReport,"%s extended-snapshot-and-malformed-delta\n",SnapshotGood?"PASS":"FAIL");if(!SnapshotGood) Failures++;
	bool FreezeGood=!NativeDDFreezeWindow(0,-1,500) && !NativeDDFreezeWindow(100,-1,99) && NativeDDFreezeWindow(100,-1,100) && NativeDDFreezeWindow(0,10,0);
	fprintf(pReport,"%s deep-freeze-start-transition\n",FreezeGood?"PASS":"FAIL");if(!FreezeGood) Failures++;
	{
		// Ordinary play must consume DD metadata layers without touching a GPU
		// or drawing synthetic entities over the author's artwork.
		FILE *pFlag=fopen("ddnet-entities","rb");bool Good=pFlag==0;if(pFlag) fclose(pFlag);
		NativeDDPrepareConnect(true);NativeDDBeginConnection();NativeDDConfirm("overlay self-test");
		CNativeDDMapInfo Info;CTile Tile={};Tile.m_Index=9;Info.m_Detected=true;Info.m_Width=Info.m_Height=1;
		Info.m_pGame=Info.m_pFront=&Tile;Info.m_pTeleView=(CTile *)calloc(1,sizeof(CTile));
		Info.m_TeleItem=2;Info.m_FrontItem=3;Info.m_SpeedItem=4;Info.m_SwitchItem=5;
		Good=Good && Info.m_pTeleView && NativeDDOverlayReady(0) && NativeDDRenderLayer(0,0,&Info,1,true);
		for(int Item=2;Good && Item<=5;Item++) Good=NativeDDRenderLayer(0,0,&Info,Item,false);
		Good=Good && !NativeDDRenderLayer(0,0,&Info,99,false);
		fprintf(pReport,"%s diagnostic-entities-off-art-preserved\n",Good?"PASS":"FAIL");if(!Good) Failures++;
		NativeDDEndConnection();
	}
	struct CCase { const char *m_pName;bool m_Request,m_Expected; };
	const CCase aCases[]={
		{"ddnet-tests/tiny-ddnet.map",true,true},
		{"ddnet-tests/bad-exit.map",true,false},
		{"ddnet-tests/bad-size.map",true,false},
		{"ddnet-tests/unsupported-tile.map",true,false},
		{"ddnet-tests/front-freeze.map",true,true},
		{"ddnet-tests/front-legacy.map",true,true},
		{"ddnet-tests/front-through6.map",true,true},
		{"ddnet-tests/front-bad-size.map",true,false},
		{"ddnet-tests/front-unsupported.map",true,false},
		{"ddnet-tests/checkpoint-tele.map",true,true},
		{"ddnet-tests/server-motion.map",true,true},
		{"ddnet-tests/switch-door.map",true,false},
		{"ddnet-tests/switch-bad-size.map",true,false},
		{"ddnet-tests/speedup-modern.map",true,true},
		{"ddnet-tests/speedup-invalid.map",true,false},
		{"ddnet-tests/deep-freeze.map",true,true},
		{"ddnet-tests/tiny-ddnet.map",false,true},
		{"maps/dm1.map",true,true},{"maps/ctf1.map",true,true},
	};
	for(const CCase &Case:aCases)
	{
		NativeDDPrepareConnect(Case.m_Request);NativeDDBeginConnection();
		CTestMap Map;CNativeDDMapInfo Info;char aError[256]={};
		Map.m_pInfo=&Info;
		bool Loaded=Map.m_Reader.Open(pStorage,Case.m_pName,IStorage::TYPE_ALL) &&
			NativeDDMapPreflight(Map.m_Reader,aError,sizeof(aError)) &&
			NativePrepareMap(Map.m_Reader,aError,sizeof(aError)) && Info.Prepare(Map.m_Reader,aError,sizeof(aError));
		bool Good=Loaded==Case.m_Expected;
		if(!Loaded) Good=Good && aError[0];
		if(Loaded)
		{
			CLayers Layers;Layers.Init(0,&Map);CCollision Collision;Collision.Init(&Layers);
			if(Info.m_Detected)
			{
				int Freeze=10*Info.m_Width+12,Tele=15*Info.m_Width+25;
				bool Front=strstr(Case.m_pName,"front-")!=0,Checkpoint=strstr(Case.m_pName,"checkpoint-tele")!=0,Modern=strstr(Case.m_pName,"speedup-modern")!=0,Motion=strstr(Case.m_pName,"server-motion")!=0 || Modern;
				bool Deep=strstr(Case.m_pName,"deep-freeze")!=0;
				Good=Good && Info.m_pGame[Freeze].m_Index==((Front || Motion)?0:Deep?12:9) && Info.m_pTele[Tele*2]==((Checkpoint || Motion)?0:1) &&
					Info.m_pTele[Tele*2+1]==(Motion?0:Checkpoint?63:26) && Info.m_pTeleView[Tele].m_Index==(Motion?0:Checkpoint?63:26) &&
					Collision.GetCollisionAt(12*32+16,10*32+16)==0;
				if(Motion)
				{
					const CNativeDDCell *pSpeed=Info.FindExtra(true,15*64+10),*pSwitch=Info.FindExtra(false,15*64+8);
					Good=Good && Info.m_SpeedCount==10 && Info.m_SwitchCount==3 && pSpeed && pSwitch &&
						pSpeed->m_aData[0]==255 && pSpeed->m_aData[1]==100 && pSpeed->m_aData[2]==(Modern?29:28) &&
						pSwitch->m_aData[1]==7 && pSwitch->m_aData[3]==3 && Info.m_pGame[15*64+28].m_Index==60;
				}
				if(Front)
				{
					Good=Good && Info.m_pFront && Info.m_pFront[Freeze].m_Index==9;
					NativeDDConfirm("front test");
					vec2 A(30*32+12,13*32+16),B(30*32+20,13*32+16);
					Good=Good && Collision.IntersectLine(A,B,0,0)!=0;
					NativeDDSetHookTrace(true);
					Good=Good && Collision.IntersectLine(A,B,0,0)==0 && Collision.CheckPoint(A);
					if(strstr(Case.m_pName,"front-through6")) Good=Good && Collision.IntersectLine(B,A,0,0)!=0;
					NativeDDSetHookTrace(false);
					Good=Good && Collision.IntersectLine(A,B,0,0)!=0;
				}
			}
			if(!Case.m_Request) Good=Good && !Info.m_Detected;
		}
		fprintf(pReport,"%s mode=%d %s %s\n",Good?"PASS":"FAIL",Case.m_Request,Case.m_pName,aError);fflush(pReport);
		if(!Good) Failures++;
	}
	// Exercise the real transactional map loader repeatedly, not just the reader.
	IEngineMap *pEngineMap=CreateEngineMap();
	bool Recovery=true;unsigned Baseline=0,Final=0;
	for(int Round=0;Round<6;Round++)
	{
		NativeDDPrepareConnect(true);NativeDDBeginConnection();
		bool OomLoaded=pEngineMap->Load("ddnet-tests/oom-after-data.map",pStorage);
		Recovery=Recovery && !OomLoaded && !pEngineMap->IsLoaded() && strstr(pEngineMap->ErrorString(),"RAM");
		Recovery=Recovery && !pEngineMap->Load("ddnet-tests/bad-exit.map",pStorage) && !pEngineMap->IsLoaded();
		const CNativeDDMapInfo *pInfo=pEngineMap->NativeDDMap();
		Recovery=Recovery && pInfo && !pInfo->m_pGame && !pInfo->m_pTele && !pInfo->m_pTeleView && !pInfo->m_pFront;
		// A rejected schema must not decompress even one raw block.
		CTestMap ReaderMap;char aError[256]={};
		bool Opened=ReaderMap.m_Reader.Open(pStorage,"ddnet-tests/unsupported-layer.map",IStorage::TYPE_ALL);
		Recovery=Recovery && Opened && !NativeDDMapPreflight(ReaderMap.m_Reader,aError,sizeof(aError)) &&
			ReaderMap.m_Reader.LoadedDataBytes()==0;
		ReaderMap.m_Reader.Close();
		Recovery=Recovery && ReaderMap.m_Reader.LoadedDataBytes()==0;
		NativeDDPrepareConnect(false);NativeDDBeginConnection();
		bool Loaded=pEngineMap->Load("maps/dm1.map",pStorage);
		Recovery=Loaded && Recovery;pEngineMap->Unload();
		Recovery=Recovery && !pEngineMap->IsLoaded();
		Final=mallinfo().uordblks;if(!Round) Baseline=Final;
	}
	// Allocator caching/alignment can vary slightly, but no per-map growth is acceptable.
	Recovery=Recovery && Final<=Baseline+4096;
	fprintf(pReport,"%s repeated-reject-to-dm1 rounds=6 heap-before=%u heap-after=%u\n",Recovery?"PASS":"FAIL",Baseline,Final);
	if(!Recovery) Failures++;
	delete pEngineMap;
	NativeDDPrepareConnect(true);NativeDDBeginConnection();
	pEngineMap=CreateEngineMap();
	bool PublicLoaded=pEngineMap->Load("ddnet-tests/Linear.map",pStorage);
	bool PublicGood=PublicLoaded;
	if(PublicLoaded)
	{
		const CNativeDDMapInfo *pInfo=pEngineMap->NativeDDMap();
		PublicGood=pInfo && pInfo->m_pFront && pInfo->m_pTele && pInfo->m_Width==338 && pInfo->m_Height==200;
		CLayers Layers;Layers.Init(0,pEngineMap);CCollision Collision;Collision.Init(&Layers);
		NativeDDConfirm("public map validation");
		int Through=-1,CheckpointCount=0;
		for(int n=0;pInfo && n<pInfo->m_Width*pInfo->m_Height;n++)
		{
			if(pInfo->m_pFront && pInfo->m_pFront[n].m_Index==5) Through=n;
			if(pInfo->m_pTele && pInfo->m_pTele[n*2+1]==63) CheckpointCount++;
		}
		PublicGood=PublicGood && Through>=0 && CheckpointCount>0;
		if(Through>=0)
		{
			vec2 A((Through%pInfo->m_Width)*32+12,(Through/pInfo->m_Width)*32+16),B=A+vec2(8,0);
					PublicGood=PublicGood && Collision.IntersectLine(A,B,0,0)!=0;
			NativeDDSetHookTrace(true);PublicGood=PublicGood && Collision.IntersectLine(A,B,0,0)==0;
			NativeDDSetHookTrace(false);PublicGood=PublicGood && Collision.IntersectLine(A,B,0,0)!=0;
		}
	}
	fprintf(pReport,"%s public-Linear-front-and-checkpoint-tele %s\n",PublicGood?"PASS":"FAIL",pEngineMap->ErrorString());
	if(!PublicGood) Failures++;
	pEngineMap->Unload();delete pEngineMap;
	if(!CheckCompactMap(pStorage,"ddnet-tests/Multeasymap.map",pReport)) Failures++;
	if(!CheckCompactMap(pStorage,"ddnet-tests/Tutorial.map",pReport)) Failures++;
	if(!CheckCompactMap(pStorage,"ddnet-tests/DayDrive.map",pReport)) Failures++;
	{
		CTile aOriginal[64*16]={},aExpanded[64*16];
		for(int y=0;y<16;y++) for(int x=0;x<32;x++)
		{
			aOriginal[y*64+x].m_Index=y+1;aOriginal[y*64+x].m_Flags=y;
			aOriginal[y*64+x].m_Skip=y%4;aOriginal[y*64+x].m_Reserved=y%7;
		}
		CNativeTileLayer Compact;bool Good=Compact.Build(aOriginal,64,16);
		if(Good)
		{
			Compact.Expand(aExpanded);Good=mem_comp(aOriginal,aExpanded,sizeof(aOriginal))==0 && Compact.Bytes()<sizeof(aOriginal)/4;
			for(int i=0;i<64*16;i++) { CTile Tile=Compact.At(i);Good=Good && mem_comp(&Tile,aOriginal+i,4)==0; }
		}
		fprintf(pReport,"%s compact-row-roundtrip-index-flags-skip-reserved\n",Good?"PASS":"FAIL");if(!Good) Failures++;
	}
	// The production SD writer must survive queue wrap, a partial final batch,
	// cancellation, and reuse without mixing bytes from two different maps.
	bool WriterGood=true;
	CNativeMapDownload Writer;
	const char *pWritePath="user/native-download-test.tmp";
	for(int Round=0;Round<2;Round++)
	{
		FILE *pFile=fopen(pWritePath,"wb");
		bool Started=pFile && Writer.Start(pFile,1024*1024+13);
		if(!Started) { if(pFile) fclose(pFile);WriterGood=false;break; }
		unsigned Offset=0;unsigned char aData[895];
		while(Offset<1024*1024+13)
		{
			unsigned Count=1024*1024+13-Offset;if(Count>sizeof(aData)) Count=sizeof(aData);
			for(unsigned i=0;i<Count;i++) aData[i]=(unsigned char)((Offset+i)*37+Round);
			if(!Writer.Write(aData,Count)) { WriterGood=false;break; }
			Offset+=Count;
		}
		WriterGood=Writer.Finish() && WriterGood;
		pFile=fopen(pWritePath,"rb");
		if(!pFile) { WriterGood=false;break; }
		Offset=0;unsigned Count;
		while((Count=fread(aData,1,sizeof(aData),pFile)))
		{
			for(unsigned i=0;i<Count;i++) if(aData[i]!=(unsigned char)((Offset+i)*37+Round)) WriterGood=false;
			Offset+=Count;
		}
		WriterGood=WriterGood && Offset==1024*1024+13;fclose(pFile);
		pFile=fopen(pWritePath,"wb");
		Started=pFile && Writer.Start(pFile,1024*1024);
		if(Started) { WriterGood=Writer.Write(aData,sizeof(aData)) && WriterGood;Writer.Finish(true); }
		else { if(pFile) fclose(pFile);WriterGood=false; }
	}
	remove(pWritePath);
	fprintf(pReport,"%s asynchronous-SD-writer-wrap-tail-cancel-reuse\n",WriterGood?"PASS":"FAIL");
	if(!WriterGood) Failures++;
	NativeDDEndConnection();fprintf(pReport,"DONE failures=%d\n",Failures);fclose(pReport);delete pStorage;gfxExit();return Failures?1:0;
}
