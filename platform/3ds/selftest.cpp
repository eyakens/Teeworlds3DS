#include <base/hash.h>
#include <engine/shared/compression.h>
#include <limits.h>
#include <math.h>
#include <string.h>
#include "platform.h"
#include "texture_geometry.h"
#include "udp_bind_policy.h"
#include "server_address.h"
#include "map_block.h"
#include "texture_backing.h"
#include "texture_alpha.h"
#include "texture_lru.h"
#include "cstick_aim.h"
#include "ddnet_compat.h"
#include "start_menu_layout.h"
#include "menu_text.h"
#include "emote_touch.h"
#include "fat_asset_name.h"
#include "texture_binding.h"
#include "log_queue.h"
#include "timing_stats.h"
#include "display_fence.h"
#include "cpu_policy.h"
#include <stdlib.h>

static void *RejectMapAllocation(size_t) { return nullptr; }

bool NativeSelfTest()
{
	{
		CNativeEmoteTouch Touch;
		if(NativeEmoteTouchTarget(160,207) || !NativeEmoteTouchTarget(160,208) ||
			!NativeEmoteTouchTarget(319,231) || NativeEmoteTouchTarget(320,220) ||
			NativeEmoteTouchTarget(160,232)) return false;
		if(Touch.Update(true,true,true,false,false)!=CNativeEmoteTouch::NONE) return false;
		// An aiming drag crossing the strip is not a fresh touch.
		if(Touch.Update(true,false,true,true,false)!=CNativeEmoteTouch::NONE) return false;
		if(Touch.Update(false,true,true,true,false)!=CNativeEmoteTouch::NONE) return false;
		if(Touch.Update(true,true,true,true,false)!=CNativeEmoteTouch::OPEN) return false;
		if(Touch.Update(true,false,true,false,false)!=CNativeEmoteTouch::NONE) return false;
		if(Touch.Update(true,false,false,false,false)!=CNativeEmoteTouch::RELEASE) return false;
		if(Touch.Update(true,false,false,false,false)!=CNativeEmoteTouch::NONE) return false;
		if(Touch.Update(true,true,true,true,false)!=CNativeEmoteTouch::OPEN) return false;
		if(Touch.Update(true,false,false,false,true)!=CNativeEmoteTouch::CANCEL) return false;
		if(Touch.Update(true,true,true,true,false)!=CNativeEmoteTouch::OPEN) return false;
		if(Touch.Update(false,false,false,false,false)!=CNativeEmoteTouch::CANCEL || Touch.m_Active) return false;
	}
	{
		auto Measure=[](const char *,int Len) { return float(Len); };
		const char *apExpected[]={"one","two","three","four"};
		bool Good=true;
		int Rows=NativeMenuWrap("one two\nthree\r\nfour",5,Measure,[&](const char *p,int Len,int Row) {
			if(Row>=4 || Len!=int(strlen(apExpected[Row])) || memcmp(p,apExpected[Row],Len)) Good=false;
		});
		if(!Good || Rows!=4) return false;
		Rows=NativeMenuWrap("\xc3\xa9\xc3\xa9\xc3\xa9",3,Measure,[&](const char *p,int Len,int) {
			if(Len!=2 || memcmp(p,"\xc3\xa9",2)) Good=false;
		});
		if(!Good || Rows!=3) return false;
		char aLong[1201];memset(aLong,'x',1200);aLong[1200]=0;
		int Bytes=0;
		Rows=NativeMenuWrap(aLong,2000,Measure,[&](const char *,int Len,int) { if(Len>500) Good=false;Bytes+=Len; });
		if(!Good || Rows!=3 || Bytes!=1200) return false;
		memset(aLong,0x80,1200);Bytes=0;
		Rows=NativeMenuWrap(aLong,40,Measure,[&](const char *,int Len,int) { if(Len>40) Good=false;Bytes+=Len; });
		if(!Good || Rows!=30 || Bytes!=1200) return false;
	}
	if(NativeNewCpuSpeedupAllowed(true,false,false) ||
		NativeNewCpuSpeedupAllowed(false,true,false) ||
		NativeNewCpuSpeedupAllowed(true,true,true) ||
		!NativeNewCpuSpeedupAllowed(true,true,false)) return false;
	{
		unsigned Waits=0;
		if(NativeWaitForDisplayLatch([]() { return false; },[&]() { ++Waits; }) || Waits) return false;
		unsigned Pending=3;
		if(NativeWaitForDisplayLatch([&]() { return Pending!=0; },[&]() { --Pending;++Waits; })!=3 || Pending || Waits!=3) return false;
	}
	if(!NativeSnapshotSelfTest()) return false;
	{
		CNativeLogQueue<16> Queue;
		char aOut[20]={};
		if(!Queue.Write("abcdefghij",10) || Queue.Read(aOut,7)!=7 || memcmp(aOut,"abcdefg",7)) return false;
		if(!Queue.Write("klmnopqrst",10) || Queue.Available()!=3) return false;
		unsigned Before=Queue.m_Size;
		if(Queue.Write("overflow",8) || Queue.m_Size!=Before) return false;
		if(Queue.Read(aOut,20)!=13 || memcmp(aOut,"hijklmnopqrst",13) || Queue.m_Size) return false;
		if(!Queue.Write("utf8:\xd0\xaf\n",8) || Queue.Read(aOut,20)!=8 || memcmp(aOut,"utf8:\xd0\xaf\n",8)) return false;
		unsigned Offset=0;bool Flushed=false;
		auto ShortWrite=[&](const void *p,unsigned Size) {
			unsigned Count=Size>2?2:Size;memcpy(aOut+Offset,p,Count);Offset+=Count;return Count;
		};
		if(!NativeLogWriteBatch("short-write",11,ShortWrite,[&]() { Flushed=true;return true; }) ||
			!Flushed || Offset!=11 || memcmp(aOut,"short-write",11)) return false;
		Flushed=false;
		if(NativeLogWriteBatch("fail",4,[](const void *,unsigned) { return 0u; },[&]() { Flushed=true;return true; }) || Flushed) return false;
		if(NativeLogWriteBatch("fail",4,[](const void *,unsigned Size) { return Size; },[]() { return false; })) return false;
		CNativeTimingStats Stats;Stats.Add(1);Stats.Add(2);Stats.Add(40);
		if(Stats.m_Count!=3 || Stats.Mean()!=43./3 || Stats.PercentileUpper(95)!=50 || Stats.m_Max!=40) return false;
		Stats.Add(300);if(Stats.PercentileUpper(100)!=-1) return false;
		Stats.Reset();if(Stats.m_Count || Stats.Mean()!=0 || Stats.PercentileUpper(95)!=-1) return false;
	}
	{
		CNativeTextureBinding Binding;
		int A=0,B=0;
		if(Binding.Matches(&A,1)) return false;
		Binding.Store(&A,1);
		if(!Binding.Matches(&A,1) || Binding.Matches(&A,2) || Binding.Matches(&B,1)) return false;
		Binding.Invalidate();
		if(Binding.Matches(&A,1)) return false;
		Binding.Store(&B,2);if(!Binding.Matches(&B,2)) return false;
	}
	{
		char aName[64];
		if(!tw_3ds_fat_asset_name("data/skins/body","STANDARD.PNG",0,aName,sizeof(aName)) || strcmp(aName,"standard.png")) return false;
		if(!tw_3ds_fat_asset_name("/3ds/teeworlds/data/ui/menuimages","EDITOR.PNG",0,aName,sizeof(aName)) || strcmp(aName,"editor.png")) return false;
		if(!tw_3ds_fat_asset_name("DATA/SKINS","DEFAULT.JSON",0,aName,sizeof(aName)) || strcmp(aName,"default.json")) return false;
		const char *apPreserve[]={"standard.png","MyTee.png","MYTEE.png","LONGERTHAN8.PNG","STANDARD.MAP","STANDARD.PNG.bak","..","."};
		for(unsigned i=0;i<sizeof(apPreserve)/sizeof(apPreserve[0]);i++)
			if(tw_3ds_fat_asset_name("data/skins/body",apPreserve[i],0,aName,sizeof(aName))) return false;
		if(tw_3ds_fat_asset_name("data/maps","STANDARD.PNG",0,aName,sizeof(aName)) ||
			tw_3ds_fat_asset_name("data/not_skins","STANDARD.PNG",0,aName,sizeof(aName)) ||
			tw_3ds_fat_asset_name("data/skins","STANDARD.PNG",1,aName,sizeof(aName)) ||
			tw_3ds_fat_asset_name("data/skins","STANDARD.PNG",0,aName,4)) return false;
	}
	CNativeStartMenuLayout Menu=NativeStartMenuLayout(1000,600);
	if(Menu.m_X<0 || Menu.m_X+Menu.m_W>1000 || Menu.m_LogoY+Menu.m_LogoH>Menu.m_Y ||
		Menu.m_Y+4*(Menu.m_ButtonH+Menu.m_Gap)+Menu.m_ButtonH>Menu.m_FooterY || Menu.m_FooterY+26>600 ||
		Menu.m_ButtonH*240/600<28 || (Menu.m_ButtonH-4)*.85f*.8f*240/600<18) return false;
	if(NativeDDFreezeWindow(100,250,99) || !NativeDDFreezeWindow(100,250,100) ||
		!NativeDDFreezeWindow(100,250,249) || NativeDDFreezeWindow(100,250,250) ||
		NativeDDFreezeWindow(-1,250,110) || !NativeDDFreezeWindow(100,-1,1000) ||
		NativeDDFreezeWindow(100,0,110)) return false;
	CNativeAimDelta Aim=NativeCstickAim(false,true,156,156,.04f);
	if(Aim.x || Aim.y) return false;
	Aim=NativeCstickAim(true,false,156,156,.04f);if(Aim.x || Aim.y) return false;
	Aim=NativeCstickAim(true,true,10,10,.04f);if(Aim.x || Aim.y) return false;
	Aim=NativeCstickAim(true,true,20,0,.04f);if(Aim.x || Aim.y) return false;
	Aim=NativeCstickAim(true,true,156,0,.04f);if(fabsf(Aim.x-24.f)>.001f || Aim.y) return false;
	Aim=NativeCstickAim(true,true,0,156,.04f);if(Aim.x || fabsf(Aim.y+24.f)>.001f) return false;
	Aim=NativeCstickAim(true,true,-156,-156,.04f);
	if(Aim.x>=0 || Aim.y<=0 || fabsf(sqrtf(Aim.x*Aim.x+Aim.y*Aim.y)-24.f)>.001f) return false;
	Aim=NativeCstickAim(true,true,156,0,1.f);if(fabsf(Aim.x-30.f)>.001f) return false;
	Aim=NativeCstickAim(true,true,156,0,-1.f);if(Aim.x || Aim.y) return false;
	Aim=NativeCstickAim(true,true,21,0,.04f);if(Aim.x<=0 || Aim.x>=.1f || Aim.y) return false;
	Aim=NativeCstickAim(true,true,156,0,.02f);if(fabsf(Aim.x*2-24.f)>.001f) return false;
	struct CNode { CNode *m_pPrev,*m_pNext; } A={},B={},C={};
	CTextureLru<CNode> Lru;Lru.Touch(A);Lru.Touch(B);Lru.Touch(C);
	if(Lru.m_pHead!=&A || Lru.m_pTail!=&C || B.m_pPrev!=&A || B.m_pNext!=&C) return false;
	Lru.Remove(B);Lru.Touch(A);
	if(Lru.m_pHead!=&C || Lru.m_pTail!=&A || C.m_pNext!=&A || A.m_pPrev!=&C || B.m_pPrev || B.m_pNext) return false;
	Lru.Remove(C);Lru.Remove(A);if(Lru.m_pHead || Lru.m_pTail) return false;
	CTextureAlpha Alpha;unsigned char aOpaque[]={10,20,30,255},aEmpty[]={99,88,77,0},aAlmostOpaque[]={0,0,0,254};
	Alpha.Begin(4);Alpha.AddRow(aOpaque,1,4);if(!Alpha.Opaque() || Alpha.Empty()) return false;
	Alpha.AddRow(aAlmostOpaque,1,4);if(Alpha.Opaque()) return false;
	Alpha.Begin(4);Alpha.AddRow(aEmpty,1,4);if(!Alpha.Empty() || Alpha.Opaque()) return false;
	Alpha.Unknown();if(Alpha.Empty() || Alpha.Opaque()) return false;
	if(TextureSinglePage(0,0,.5f,1,1024,512,512,512)!=0 ||
		TextureSinglePage(.5f,0,1,1,1024,512,512,512)!=1 ||
		TextureSinglePage(.49f,0,.51f,1,1024,512,512,512)!=-1 ||
		TextureSinglePage(-.1f,0,.1f,1,1024,512,512,512)!=-1 ||
		TextureSinglePage(1,1,1,1,1025,517,512,512)!=5) return false;
	{
		float X[]={0,400,400,0},Y[]={0,0,240,240},U[]={0,1,1,0},V[]={0,0,1,1};
		int Corner[]={0,1,2,3},Flipped[]={1,0,3,2};
		if(!TextureQuadCanGroupPages(X,Y,U,V,Corner) || !TextureQuadCanGroupPages(X,Y,U,V,Flipped)) return false;
		X[2]=-20;if(TextureQuadCanGroupPages(X,Y,U,V,Corner)) return false;
		X[2]=400;U[2]=-1;if(TextureQuadCanGroupPages(X,Y,U,V,Corner)) return false;
		U[2]=1;V[2]=0;if(TextureQuadCanGroupPages(X,Y,U,V,Corner)) return false;
		V[2]=1;X[0]=HUGE_VALF;if(TextureQuadCanGroupPages(X,Y,U,V,Corner)) return false;
	}
	{
		CClipVertex Triangle[3]={{0,0,0,0},{4096,0,8,0},{4096,4096,8,8}};
		float Screen[]={400,400,800,640},Bounds[4];
		if(!TextureVisibleUVBounds(Triangle,Screen,1024,1024,Bounds) || Bounds[0]>.78125f || Bounds[2]<1.5625f || Bounds[2]>2.f) return false;
		int Samples=0;
		for(int a=0;a<=100;a++) for(int b=0;b<=100-a;b++)
		{
			float X=(a+b)*40.96f,Y=b*40.96f,U=(a+b)*.08f,V=b*.08f;
			if(X<400 || X>800 || Y<400 || Y>640) continue;
			if(U<Bounds[0] || U>Bounds[2] || V<Bounds[1] || V>Bounds[3]) return false;
			Samples++;
		}
		if(!Samples) return false;
		Triangle[2]=Triangle[1];if(TextureVisibleUVBounds(Triangle,Screen,1024,1024,Bounds)) return false;
		Triangle[2]={4096,4096,8,8};Triangle[0].u=9;
		if(TextureVisibleUVBounds(Triangle,Screen,1024,1024,Bounds)) return false;
	}
	if(!tw_3ds_udp_random_port(0,0) || !tw_3ds_udp_random_port(0,1) ||
		tw_3ds_udp_random_port(8303,0) || !tw_3ds_udp_random_port(8303,1)) return false;
	const char *aGood[]={"127.0.0.1:8303","example.org","game.example:65535","localhost:1"};
	const char *aBad[]={"",":8303","host:0","host:65536","host:99999999999","host;quit","host:8303:1","[::1]:8303","bad host"};
	for(const char *p:aGood) if(!tw_3ds_valid_server_address(p)) return false;
	for(const char *p:aBad) if(tw_3ds_valid_server_address(p)) return false;
	const char aMapBytes[]="map-tile-data";
	unsigned char aCompressed[128];uLongf CompressedSize=sizeof(aCompressed);
	if(compress2(aCompressed,&CompressedSize,(const Bytef *)aMapBytes,sizeof(aMapBytes),Z_BEST_SPEED)!=Z_OK) return false;
	void *pBlock=(void *)1;
	if(tw_3ds_unpack_map_block(aCompressed,CompressedSize,sizeof(aMapBytes),RejectMapAllocation,free,&pBlock)!=TW_MAP_BLOCK_MEMORY || pBlock) return false;
	if(tw_3ds_unpack_map_block(aCompressed,CompressedSize,sizeof(aMapBytes),malloc,free,&pBlock)!=TW_MAP_BLOCK_OK) return false;
	bool MapBytesMatch=memcmp(pBlock,aMapBytes,sizeof(aMapBytes))==0;free(pBlock);if(!MapBytesMatch) return false;
	aCompressed[0]^=255;
	if(tw_3ds_unpack_map_block(aCompressed,CompressedSize,sizeof(aMapBytes),malloc,free,&pBlock)!=TW_MAP_BLOCK_INVALID || pBlock) return false;
	unsigned char aPixels[4096],aDecoded[4096];
	for(unsigned i=0;i<sizeof(aPixels);i++) aPixels[i]=(i*73+(i>>3)*29)&255;
	CTwTextureEncoder Encoder;
	if(!TwTextureEncoderOpen(&Encoder,sizeof(aPixels))) return false;
	bool Encoded=true;
	for(unsigned i=0;i<sizeof(aPixels);i+=97)
	{
		unsigned Bytes=sizeof(aPixels)-i;if(Bytes>97) Bytes=97;
		if(!TwTextureEncoderWrite(&Encoder,aPixels+i,Bytes,i+Bytes==sizeof(aPixels))) { Encoded=false;break; }
	}
	uLongf PixelSize=sizeof(aDecoded);
	bool PixelsMatch=Encoded && uncompress(aDecoded,&PixelSize,Encoder.m_pData,Encoder.m_Size)==Z_OK &&
		PixelSize==sizeof(aPixels) && memcmp(aDecoded,aPixels,sizeof(aPixels))==0;
	TwTextureEncoderClose(&Encoder);if(!PixelsMatch) return false;
	char Hash[SHA256_MAXSTRSIZE];
	sha256_str(sha256("abc",3),Hash,sizeof(Hash));
	if(strcmp(Hash,"ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad")) return false;
	md5_str(md5("abc",3),Hash,sizeof(Hash));
	if(strcmp(Hash,"900150983cd24fb0d6963f7d28e17f72")) return false;
	const int aValues[]={0,1,-1,63,64,127,128,-64,-65,INT_MAX,INT_MIN};
	for(unsigned i=0;i<sizeof(aValues)/sizeof(aValues[0]);i++)
	{
		unsigned char aBytes[16];int Result=0;
		unsigned char *pEnd=CVariableInt::Pack(aBytes,aValues[i]);
		const unsigned char *pRead=CVariableInt::Unpack(aBytes,&Result);
		if(pRead!=pEnd || Result!=aValues[i]) return false;
	}
	// Clip a right triangle into four UV tiles. Geometry, area and interpolated
	// colors must survive splitting, including its non-axis-aligned edge.
	CClipVertex Triangle[]={{0,0,0,0,0,0,0,1},{100,0,1,0,1,0,0,1},{0,50,0,1,0,1,0,1}};
	float Area=0;
	for(int y=0;y<2;y++) for(int x=0;x<2;x++)
	{
		CClipVertex Polygon[12];
		int Count=ClipTextureTriangle(Triangle,x*.5f,y*.5f,(x+1)*.5f,(y+1)*.5f,Polygon);
		for(int i=0;i<Count;i++)
		{
			if(fabsf(Polygon[i].x-Polygon[i].u*100)>0.001f || fabsf(Polygon[i].y-Polygon[i].v*50)>0.001f ||
				fabsf(Polygon[i].r-Polygon[i].u)>0.001f || fabsf(Polygon[i].g-Polygon[i].v)>0.001f) return false;
		}
		for(int i=1;i+1<Count;i++)
			Area+=fabsf((Polygon[i].x-Polygon[0].x)*(Polygon[i+1].y-Polygon[0].y)-
				(Polygon[i].y-Polygon[0].y)*(Polygon[i+1].x-Polygon[0].x))*.5f;
	}
	if(fabsf(Area-2500.f)>0.01f) return false;
	NativeStatus("ARM self-tests: SHA/MD5, varint,\nUV clipping, UDP, map OOM checks passed.");
	return true;
}
