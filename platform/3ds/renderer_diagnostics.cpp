#include <3ds.h>
#include <citro3d.h>
#include <engine/graphics.h>
#include <engine/textrender.h>
#include <engine/storage.h>
#include <stdio.h>
#include <string.h>
#include <base/system.h>
#include "platform.h"
#include "native_log.h"
#include "compact_tiles.h"
#include <game/client/render.h>
#include <zlib.h>

static unsigned long TileFrameCrc()
{
	gspWaitForVBlank();u16 W,H;u8 *p=gfxGetFramebuffer(GFX_TOP,GFX_LEFT,&W,&H);
	GSPGPU_InvalidateDataCache(p,W*H*3);
	return crc32(0,p,W*H*3);
}
static bool QuadPageDiagnostics(IEngineGraphics *pGraphics)
{
	FILE *p=fopen("user/quad-page-results.txt","w");if(!p) return true;
	auto Cloud=pGraphics->LoadTexture("mapres/bg_cloud1.png",IStorage::TYPE_ALL,CImageInfo::FORMAT_AUTO,0);
	auto Game=pGraphics->LoadTexture("game.png",IStorage::TYPE_ALL,CImageInfo::FORMAT_AUTO,0);
	u8 *pPixels=(u8 *)malloc(512*512*4);
	IGraphics::CTextureHandle Pattern;
	if(pPixels)
	{
		for(int y=0;y<512;y++) for(int x=0;x<512;x++)
		{
			u8 *q=pPixels+(y*512+x)*4;
			q[0]=x%251;q[1]=y%239;q[2]=((x/8+y/8)%2)?224:32;q[3]=96+(x+y)%160;
		}
		Pattern=pGraphics->LoadTextureRaw(512,512,CImageInfo::FORMAT_RGBA,pPixels,CImageInfo::FORMAT_RGBA,0);free(pPixels);
	}
	int Failures=0;
	FILE *pPipeline=fopen("pipeline-test","rb");bool Pipeline=pPipeline!=NULL;if(pPipeline) fclose(pPipeline);
	for(int Case=0;Case<(Pipeline?40:32);Case++)
	{
		CNativeRenderCounters Before,After;NativeGetRenderCounters(&Before);
		int64 Began=time_get();
		for(int Frame=0;Frame<3;Frame++)
		{
			pGraphics->Clear(.08f,.10f,.15f);pGraphics->MapScreen(0,0,400,240);
			pGraphics->BlendNormal();pGraphics->TextureSet(Case==10?Game:(Case==3 || Case==9 || Case==12 || Case>=16)?Pattern:Cloud);
			if(Case==9) pGraphics->WrapClamp();else pGraphics->WrapNormal();
			pGraphics->QuadsBegin();pGraphics->SetColor(.8f,.6f,.9f,.7f);
			if(Case==1) pGraphics->QuadsSetSubset(-1,-1,3,3);
			if(Case==9) pGraphics->QuadsSetSubset(-.5f,-.5f,1.5f,1.5f);
			if(Case==10) pGraphics->QuadsSetSubset(.45f,.2f,.6f,.7f);
			if(Case==14) pGraphics->QuadsSetSubset(-9,0,1,1);
			if(Case==7) pGraphics->QuadsSetSubsetFree(0,0,1,1,1,0,0,1);
			if(Case==8) pGraphics->QuadsSetSubset(.5f,0,.5f,1);
			if(Case==12) pGraphics->QuadsSetSubsetFree(1,1,0,1,0,0,1,0);
			if(Case==3 || Case==5 || Case==6) pGraphics->QuadsSetSubsetFree(0,0,1,0,0,1,1,1);
			if(Case==2) pGraphics->QuadsSetRotation(.31f);
			if(Case>=16)
			{
				// Deterministic overlapping transparent quads: grouping must not
				// leak across objects, even when pages/repeats/gradients differ.
				unsigned Seed=0x327ad19u+Case;
				auto Next=[&]() { Seed=Seed*1664525u+1013904223u;return (Seed>>8)*(1.f/16777216.f); };
				for(int n=0;n<16;n++)
				{
					float X=Next()*420-120,Y=Next()*280-80,W=80+Next()*340,H=60+Next()*220;
					float U=Next()*2-1,V=Next()*2-1;
					pGraphics->QuadsSetSubset(U,V,U+.2f+Next()*2.8f,V+.2f+Next()*2.8f);
					pGraphics->QuadsSetRotation(Next()*1.6f-.8f);
					IGraphics::CColorVertex Colors[4];
					for(int c=0;c<4;c++) Colors[c]=IGraphics::CColorVertex(c,Next(),Next(),Next(),.2f+Next()*.7f);
					pGraphics->SetColorVertex(Colors,4);
					IGraphics::CQuadItem Q(X,Y,W,H);pGraphics->QuadsDrawTL(&Q,1);
				}
			}
			else if(Case==3)
			{
				IGraphics::CColorVertex Colors[]={{0,1,.2f,.1f,.2f},{1,.1f,1,.2f,.8f},{2,.2f,.1f,1,.4f},{3,1,1,1,1}};
				pGraphics->SetColorVertex(Colors,4);
				IGraphics::CFreeformItem Q(-80,-20,360,30,30,260,450,210);pGraphics->QuadsDrawFreeform(&Q,1);
			}
			else if(Case==5 || Case==6)
			{
				IGraphics::CFreeformItem Q(0,0,400,Case==5?240:0,0,240,Case==5?400:120,Case==5?0:80);pGraphics->QuadsDrawFreeform(&Q,1);
			}
			else
			{
				IGraphics::CQuadItem Q(Case==11?-1600.f:0,Case==11?-900.f:0,Case==11?4000.f:Case==13?2000000.f:Case==15?0.f:400.f,Case==11?2400.f:240.f);
				pGraphics->QuadsDrawTL(&Q,1);
			}
			pGraphics->QuadsEnd();
			if(Case>=32)
			{
				// Commands must retain projection/scissor/blend/wrap independently.
				for(int n=0;n<20;n++)
				{
					pGraphics->MapScreen(0,0,400+n,240+n);
					pGraphics->ClipEnable(n*3,n*2,350-n*4,210-n*3);
					if(n%2) pGraphics->BlendAdditive();else pGraphics->BlendNormal();
					pGraphics->TextureSet(n%2?Game:Cloud);
					pGraphics->QuadsBegin();pGraphics->SetColor(.3f,.8f,.5f,.4f);
					IGraphics::CQuadItem Q(n*7,n*4,120,80);pGraphics->QuadsDrawTL(&Q,1);pGraphics->QuadsEnd();
				}
				pGraphics->ClipDisable();pGraphics->MapScreen(0,0,400,240);pGraphics->BlendNormal();
				if(Case%2) pGraphics->Clear(.15f,.08f,.10f); // ordered clear after draws
				u8 Pixels[8*8*4];
				memset(Pixels,255,sizeof(Pixels));
				auto Dynamic=pGraphics->LoadTextureRaw(8,8,CImageInfo::FORMAT_RGBA,Pixels,CImageInfo::FORMAT_RGBA,0);
				auto DrawDynamic=[&](int X) {
					pGraphics->TextureSet(Dynamic);pGraphics->QuadsBegin();pGraphics->SetColor(1,1,1,1);
					IGraphics::CQuadItem Q(X,50,80,80);pGraphics->QuadsDrawTL(&Q,1);pGraphics->QuadsEnd();
				};
				DrawDynamic(20);
				for(int i=0;i<64;i++) { Pixels[i*4]=32;Pixels[i*4+3]=(Case%4)?96:255; }
				pGraphics->LoadTextureRawSub(Dynamic,0,0,8,8,CImageInfo::FORMAT_RGBA,Pixels);
				DrawDynamic(120);
				pGraphics->UnloadTexture(&Dynamic); // queued draw before retirement
			}
			if(Case==4 || Case==11)
			{
				pGraphics->TextureSet(Game);pGraphics->QuadsBegin();pGraphics->SetColor(.4f,.8f,.5f,.6f);
				IGraphics::CQuadItem Q(40,30,300,170);pGraphics->QuadsDrawTL(&Q,1);pGraphics->QuadsEnd();
			}
			pGraphics->WrapNormal();pGraphics->Swap();
		}
		NativeGetRenderCounters(&After);
		bool Good=Cloud.IsValid() && Game.IsValid() && Pattern.IsValid();
		fprintf(p,"%s case=%d crc=%08lx vertices=%llu candidates=%llu draws=%llu binds=%llu elapsed-ms=%.3f\n",Good?"PASS":"FAIL",Case,TileFrameCrc(),
			After.m_Vertices-Before.m_Vertices,After.m_ClippedTriangles-Before.m_ClippedTriangles,After.m_Draws-Before.m_Draws,
			After.m_TexBinds-Before.m_TexBinds,(time_get()-Began)*1000.0/time_freq());
		if(!Good) Failures++;
	}
	pGraphics->UnloadTexture(&Cloud);pGraphics->UnloadTexture(&Game);pGraphics->UnloadTexture(&Pattern);
	fprintf(p,"DONE failures=%d\n",Failures);fclose(p);return true;
}
static bool TextureBindingDiagnostics(IEngineGraphics *pGraphics)
{
	FILE *p=fopen("user/texture-binding-results.txt","w");if(!p) return true;
	u8 aPixels[8*8*4];
	auto Fill=[&](int Green) { for(int i=0;i<64;i++) { aPixels[i*4]=(i%8)*32;aPixels[i*4+1]=Green;aPixels[i*4+2]=(i/8)*32;aPixels[i*4+3]=255; } };
	Fill(32);
	auto Texture=pGraphics->LoadTextureRaw(8,8,CImageInfo::FORMAT_RGBA,aPixels,CImageInfo::FORMAT_RGBA,0);
	Fill(192);
	auto Other=pGraphics->LoadTextureRaw(8,8,CImageInfo::FORMAT_RGBA,aPixels,CImageInfo::FORMAT_RGBA,0);
	int Failures=0;
	for(int Case=0;Case<6;Case++)
	{
		CNativeRenderCounters Before,After;NativeGetRenderCounters(&Before);
		for(int Frame=0;Frame<3;Frame++)
		{
			pGraphics->Clear(.08f,.10f,.15f);pGraphics->MapScreen(0,0,400,240);
			for(int Draw=0;Draw<12;Draw++)
			{
				if(Case==2 && Draw==6)
				{
					Fill(64+Frame*48);pGraphics->LoadTextureRawSub(Texture,0,0,8,8,CImageInfo::FORMAT_RGBA,aPixels);
				}
				if(Case==3 && Draw==6)
				{
					pGraphics->UnloadTexture(&Texture);Fill(96+Frame*32);
					Texture=pGraphics->LoadTextureRaw(8,8,CImageInfo::FORMAT_RGBA,aPixels,CImageInfo::FORMAT_RGBA,0);
				}
				pGraphics->TextureSet(Case==4 && Draw%2?Other:Texture);
				if(Case==1 && Draw%2) pGraphics->WrapClamp();else pGraphics->WrapNormal();
				// Each batch must really flush, even with unchanged texture.
				pGraphics->BlendNormal();pGraphics->ClipEnable((Draw%4)*100,(Draw/4)*80,100,80);
				pGraphics->QuadsBegin();pGraphics->SetColor(1,1,1,1);
				pGraphics->QuadsSetSubset(-.5f,-.5f,1.5f,1.5f);
				IGraphics::CQuadItem Quad((Draw%4)*100,(Draw/4)*80,100,80);pGraphics->QuadsDrawTL(&Quad,1);pGraphics->QuadsEnd();
				pGraphics->ClipDisable();
				if(Case==5 && Draw==6) pGraphics->Swap();
			}
			pGraphics->WrapNormal();pGraphics->Swap();
		}
		NativeGetRenderCounters(&After);
		bool Good=Texture.IsValid() && Other.IsValid() && After.m_Draws>Before.m_Draws;
		fprintf(p,"%s case=%d crc=%08lx vertices=%llu draws=%llu binds=%llu skips=%llu\n",Good?"PASS":"FAIL",Case,TileFrameCrc(),
			After.m_Vertices-Before.m_Vertices,After.m_Draws-Before.m_Draws,After.m_TexBinds-Before.m_TexBinds,After.m_TexBindSkips-Before.m_TexBindSkips);
		if(!Good) Failures++;
	}
	pGraphics->UnloadTexture(&Texture);pGraphics->UnloadTexture(&Other);
	fprintf(p,"DONE failures=%d\n",Failures);fclose(p);return true;
}
static void TileEnvelope(float Time,int Env,float *p,void *) { p[0]=.7f;p[1]=.9f;p[2]=.5f;p[3]=.6f; }
static bool PageVisibilityDiagnostics(IEngineGraphics *pGraphics)
{
	auto Texture=pGraphics->LoadTexture("game.png",IStorage::TYPE_ALL,CImageInfo::FORMAT_AUTO,0);
	FILE *p=fopen("user/page-visibility-results.txt","w");if(!p) return true;int Failures=0;
	for(int Case=0;Case<4;Case++)
	{
		CNativeRenderCounters Before,After;NativeGetRenderCounters(&Before);
		for(int Frame=0;Frame<3;Frame++)
		{
			pGraphics->Clear(.08f,.10f,.15f);pGraphics->MapScreen(0,0,400,240);pGraphics->TextureSet(Texture);pGraphics->BlendNormal();pGraphics->QuadsBegin();
			pGraphics->SetColor(.7f,.5f,.6f,.7f);
			pGraphics->QuadsSetSubset(Case==2?-2:0,Case==2?-1:0,Case==2?5:1,Case==2?4:1);
			if(Case==3)
			{
				IGraphics::CFreeformItem Q(-2400,-1600,2400,1600,-2400,-1400,2400,1800);pGraphics->QuadsDrawFreeform(&Q,1);
			}
			else
			{
				pGraphics->QuadsSetRotation(Case==1?.3f:0);IGraphics::CQuadItem Q(-700,-300,2000,1000);pGraphics->QuadsDrawTL(&Q,1);
			}
			pGraphics->QuadsEnd();pGraphics->Swap();
		}
		NativeGetRenderCounters(&After);bool Good=Texture.IsValid();
		fprintf(p,"%s case=%d crc=%08lx candidates=%llu vertices=%llu draws=%llu\n",Good?"PASS":"FAIL",Case,TileFrameCrc(),After.m_ClippedTriangles-Before.m_ClippedTriangles,After.m_Vertices-Before.m_Vertices,After.m_Draws-Before.m_Draws);
		if(!Good) Failures++;
	}
	fprintf(p,"DONE failures=%d\n",Failures);fclose(p);pGraphics->UnloadTexture(&Texture);return true;
}
static bool FramePixelMatches(int X,int Y,int R,int G,int B,int *pActual)
{
	u16 W,H;u8 *p=gfxGetFramebuffer(GFX_TOP,GFX_LEFT,&W,&H);
	GSPGPU_InvalidateDataCache(p,W*H*3);
	const u8 *pPixel=p+(X*240+239-Y)*3;
	pActual[0]=pPixel[2];pActual[1]=pPixel[1];pActual[2]=pPixel[0];
	return abs(pActual[0]-R)<=2 && abs(pActual[1]-G)<=2 && abs(pActual[2]-B)<=2;
}
static bool AtlasDiagnostics(IEngineGraphics *pGraphics)
{
	FILE *p=fopen("user/atlas-render-results.txt","w");if(!p) return true;
	u8 *pPixels=(u8 *)malloc(512*512*4);if(!pPixels) { fprintf(p,"FAIL allocation\nDONE failures=1\n");fclose(p);return true; }
	for(int y=0;y<512;y++) for(int x=0;x<512;x++)
	{
		u8 *q=pPixels+(y*512+x)*4;q[0]=(y/32)*16+x/32;q[1]=16+(y%32)*6;q[2]=16+(x%32)*6;q[3]=255;
	}
	CRenderTools Tools;Tools.Init(0,pGraphics,0);int Failures=0,aActual[3]={};
	// First establish that framebuffer sampling itself has the right axes/channels.
	for(int Frame=0;Frame<3;Frame++)
	{
		pGraphics->Clear(0,0,0);pGraphics->MapScreen(0,0,400,240);pGraphics->TextureClear();pGraphics->BlendNone();pGraphics->QuadsBegin();
		for(int c=0;c<4;c++) { pGraphics->SetColor(c==0?1:0,c==1?1:0,c>=2?1:0,1);IGraphics::CQuadItem Q((c%2)*200,(c/2)*120,200,120);pGraphics->QuadsDrawTL(&Q,1); }
		pGraphics->QuadsEnd();pGraphics->Swap();
	}
	gspWaitForVBlank();bool Calibration=true;
	for(int c=0;c<4;c++) Calibration=FramePixelMatches(100+(c%2)*200,60+(c/2)*120,c==0?255:0,c==1?255:0,c>=2?255:0,aActual) && Calibration;
	fprintf(p,"%s framebuffer-axes\n",Calibration?"PASS":"FAIL");if(!Calibration) Failures++;
	const int aIndices[]={1,33,102,201};
	for(int Mode=0;Mode<3;Mode++)
	{
		int LoadFlags=Mode==0?0:Mode==1?IGraphics::TEXLOAD_ARRAY_256:IGraphics::TEXLOAD_MULTI_DIMENSION;
		auto Texture=pGraphics->LoadTextureRaw(512,512,CImageInfo::FORMAT_RGBA,pPixels,CImageInfo::FORMAT_RGBA,LoadFlags);
		for(int Index:aIndices) for(int Flags=0;Flags<8;Flags++)
		{
			int TileFlags=(Flags&1?TILEFLAG_VFLIP:0)|(Flags&2?TILEFLAG_HFLIP:0)|(Flags&4?TILEFLAG_ROTATE:0);
			CTile Tile={};Tile.m_Index=Index;Tile.m_Flags=TileFlags|TILEFLAG_OPAQUE;
			for(int Frame=0;Frame<3;Frame++)
			{
				pGraphics->Clear(0,0,0);pGraphics->MapScreen(0,0,16,16);pGraphics->TextureSet(Texture);pGraphics->BlendNone();
				Tools.RenderTilemap(&Tile,1,1,16,vec4(1,1,1,1),LAYERRENDERFLAG_OPAQUE,TileEnvelope,0,-1,0);
				pGraphics->Swap();
			}
			gspWaitForVBlank();bool Good=Texture.IsValid();int BadCorner=-1;
			for(int c=0;c<4;c++)
			{
				float U=c%2?.75f:.25f,V=c/2?.75f:.25f;
				if(Flags&4) { float Old=U;U=V;V=1-Old; }
				if(Flags&1) U=1-U;
				if(Flags&2) V=1-V;
				int G=(int)(16+(V*32-.5f)*6+.5f),B=(int)(16+(U*32-.5f)*6+.5f);
				if(!FramePixelMatches(100+(c%2)*200,60+(c/2)*120,Index,G,B,aActual)) { Good=false;BadCorner=c;break; }
			}
			fprintf(p,"%s mode=%d index=%d flags=%d bad-corner=%d actual=%d,%d,%d\n",Good?"PASS":"FAIL",Mode,Index,Flags,BadCorner,aActual[0],aActual[1],aActual[2]);if(!Good) Failures++;
		}
		pGraphics->UnloadTexture(&Texture);
	}
	free(pPixels);fprintf(p,"DONE failures=%d\n",Failures);fclose(p);return true;
}
static bool BlendDiagnostics(IEngineGraphics *pGraphics)
{
	u8 aHalf[8*8*4],aOpaque[8*8*4],aRgb[8*8*3],aAlpha[8*8];
	memset(aHalf,255,sizeof(aHalf));memset(aOpaque,255,sizeof(aOpaque));memset(aRgb,255,sizeof(aRgb));memset(aAlpha,128,sizeof(aAlpha));
	for(int i=0;i<64;i++) aHalf[i*4+3]=128;
	IGraphics::CTextureHandle aTextures[]={
		pGraphics->LoadTextureRaw(8,8,CImageInfo::FORMAT_RGBA,aHalf,CImageInfo::FORMAT_RGBA,0),
		pGraphics->LoadTextureRaw(8,8,CImageInfo::FORMAT_RGBA,aOpaque,CImageInfo::FORMAT_RGBA,0),
		pGraphics->LoadTextureRaw(8,8,CImageInfo::FORMAT_RGB,aRgb,CImageInfo::FORMAT_RGB,0),
		pGraphics->LoadTextureRaw(8,8,CImageInfo::FORMAT_ALPHA,aAlpha,CImageInfo::FORMAT_ALPHA,0)};
	FILE *p=fopen("user/blend-render-results.txt","w");if(!p) return true;
	// Original 0.7 backend: RGBA textures are premultiplied, source factor ONE.
	// RGB/ALPHA textures retain SRC_ALPHA; untextured draws default to ONE.
	const int aTexture[]={0,1,0,2,3,-1};const int aExpected[]={64,128,128,64,64,128};
	int Failures=0;
	for(int Case=0;Case<6;Case++)
	{
		for(int Frame=0;Frame<3;Frame++)
		{
			pGraphics->Clear(0,0,0);pGraphics->MapScreen(0,0,400,240);pGraphics->BlendNormal();
			if(aTexture[Case]<0) pGraphics->TextureClear();else pGraphics->TextureSet(aTextures[aTexture[Case]]);
			pGraphics->QuadsBegin();float Color=Case==2 || Case==4?1.f:.5f;
			pGraphics->SetColor(Color,Color,Color,Case==2?1.f:.5f);
			IGraphics::CQuadItem Quad(0,0,400,240);pGraphics->QuadsDrawTL(&Quad,1);pGraphics->QuadsEnd();pGraphics->Swap();
		}
		gspWaitForVBlank();u16 W,H;u8 *pFrame=gfxGetFramebuffer(GFX_TOP,GFX_LEFT,&W,&H);GSPGPU_InvalidateDataCache(pFrame,W*H*3);
		const u8 *pPixel=pFrame+((W*H)/2+W/2)*3;bool Good=true;
		for(int c=0;c<3;c++) if(abs((int)pPixel[c]-aExpected[Case])>2) Good=false;
		fprintf(p,"%s case=%d expected=%d actual=%u,%u,%u\n",Good?"PASS":"FAIL",Case,aExpected[Case],pPixel[0],pPixel[1],pPixel[2]);
		if(!Good) Failures++;
	}
	fprintf(p,"DONE failures=%d\n",Failures);fclose(p);
	for(auto &Texture:aTextures) pGraphics->UnloadTexture(&Texture);
	return true;
}
static bool CompactTileDiagnostics(IEngineGraphics *pGraphics)
{
	CTile aTiles[128*64]={};
	for(int y=0;y<64;y++) for(int x=0;x<128;x++) if(x%24<8 && y%8<4)
	{
		aTiles[y*128+x].m_Index=(x/24+y/8)%2?16:1;
		aTiles[y*128+x].m_Flags=(x/4+y)%16;
	}
	CNativeTileLayer Compact;
	bool Good=Compact.Build(aTiles,128,64);
	CRenderTools Tools;Tools.Init(0,pGraphics,0);
	auto Texture=pGraphics->LoadTexture("mapres/grass_main.png",IStorage::TYPE_ALL,CImageInfo::FORMAT_AUTO,IGraphics::TEXLOAD_ARRAY_256);
	FILE *pReport=fopen("user/compact-tile-render-results.txt","w");if(!pReport) return true;
	int Failures=0;
	for(int View=0;View<6;View++)
	{
		for(int Frame=0;Frame<3;Frame++) { pGraphics->Clear(.08f,.10f,.15f);pGraphics->Swap(); }
		unsigned long Blank=TileFrameCrc();
		unsigned long aCrc[2]={};
		for(int Mode=0;Mode<2;Mode++)
		{
			for(int Frame=0;Frame<3;Frame++)
			{
				pGraphics->Clear(.08f,.10f,.15f);
				bool Border=View==0 || View==3;
				pGraphics->MapScreen(Border?-64:View*80,Border?-48:View*24,Border?400:View*80+400,Border?240:View*24+240);
				// Full map contains >1024 nonempty cells: exercise queue flush.
				if(View>=4) pGraphics->MapScreen(0,0,2048,1024);
				pGraphics->TextureSet(Texture);
				vec4 Color(1,.8f,.9f,View==2?.5f:1);
				pGraphics->BlendNone();
				Tools.RenderTilemap(aTiles,128,64,16,Color,(View==3?0:TILERENDERFLAG_EXTEND)|LAYERRENDERFLAG_OPAQUE,TileEnvelope,0,View==1?0:-1,0,Mode?&Compact:0,Mode==0);
				pGraphics->BlendNormal();
				Tools.RenderTilemap(aTiles,128,64,16,Color,(View==3?0:TILERENDERFLAG_EXTEND)|LAYERRENDERFLAG_TRANSPARENT,TileEnvelope,0,View==1?0:-1,0,Mode?&Compact:0,Mode==0);
				pGraphics->Swap();
			}
			aCrc[Mode]=TileFrameCrc();
		}
		bool Match=Good && Texture.IsValid() && aCrc[0]==aCrc[1] && aCrc[0]!=Blank;
		fprintf(pReport,"%s view=%d dense=%08lx compact=%08lx\n",Match?"PASS":"FAIL",View,aCrc[0],aCrc[1]);
		if(!Match) Failures++;
	}
	fprintf(pReport,"DONE failures=%d\n",Failures);fclose(pReport);
	pGraphics->UnloadTexture(&Texture);return true;
}

static bool TileBatchBenchmark(IEngineGraphics *pGraphics)
{
	CTile aTiles[128*64]={};const int aIndices[]={1,16,17,18,32,33};
	for(int y=0;y<64;y++) for(int x=0;x<128;x++)
	{
		CTile &Tile=aTiles[y*128+x];Tile.m_Index=aIndices[(x+2*y)%6];
		Tile.m_Flags=((x+y)&1?TILEFLAG_OPAQUE:0) | ((x+y)%4==0?TILEFLAG_ROTATE:0);
	}
	CRenderTools Tools;Tools.Init(0,pGraphics,0);
	auto Texture=pGraphics->LoadTexture("mapres/grass_main.png",IStorage::TYPE_ALL,CImageInfo::FORMAT_AUTO,IGraphics::TEXLOAD_ARRAY_256);
	CNativeRenderCounters Start={},End={};double Cpu=0,Gpu=0;int64 Began=0;
	for(int Frame=0;Frame<68;Frame++)
	{
		pGraphics->Clear(.08f,.10f,.15f);pGraphics->TextureSet(Texture);
		for(int Layer=0;Layer<4;Layer++)
		{
			pGraphics->MapScreen(-32+Layer*8,-16+Layer*4,400+Layer*8,240+Layer*4);
			vec4 Color(1,.8f,.9f,Layer==0?1:.35f);
			pGraphics->BlendNone();Tools.RenderTilemap(aTiles,128,64,16,Color,TILERENDERFLAG_EXTEND|LAYERRENDERFLAG_OPAQUE,TileEnvelope,0,-1,0);
			pGraphics->BlendNormal();Tools.RenderTilemap(aTiles,128,64,16,Color,TILERENDERFLAG_EXTEND|LAYERRENDERFLAG_TRANSPARENT,TileEnvelope,0,-1,0);
		}
		pGraphics->Swap();
		if(Frame==7) { NativeGetRenderCounters(&Start);Began=time_get(); }
		if(Frame>=8) { Cpu+=C3D_GetProcessingTime();Gpu+=C3D_GetDrawingTime(); }
	}
	NativeGetRenderCounters(&End);
	FILE *p=fopen("user/tile-bench-results.json","w");
	if(p)
	{
		fprintf(p,"{\"reference\":%s,\"frames\":60,\"draws\":%llu,\"vertices\":%llu,\"cpu_ms_per_frame\":%.5f,\"gpu_ms_per_frame\":%.5f,\"elapsed_ms\":%.3f,\"rgb_crc\":%lu}\n",
			NativeGraphicsPerfReference()?"true":"false",End.m_Draws-Start.m_Draws,End.m_Vertices-Start.m_Vertices,Cpu/60,Gpu/60,(time_get()-Began)*1000.0/time_freq(),TileFrameCrc());fclose(p);
	}
	pGraphics->UnloadTexture(&Texture);return true;
}

// Developer-only optical regression screen. Enabled by an empty renderer-test
// file in /3ds/teeworlds; the flag is never included in the SD-card package.
bool NativeRendererDiagnostics(IEngineGraphics *pGraphics,IEngineTextRender *pText)
{
	if(NativeLogDiagnostics()) return true;
	FILE *pQuadPageFlag=fopen("quad-page-test","rb");
	if(pQuadPageFlag) { fclose(pQuadPageFlag);return QuadPageDiagnostics(pGraphics); }
	FILE *pBindingFlag=fopen("texture-binding-test","rb");
	if(pBindingFlag) { fclose(pBindingFlag);return TextureBindingDiagnostics(pGraphics); }
	FILE *pPageFlag=fopen("page-visibility-test","rb");
	if(pPageFlag) { fclose(pPageFlag);return PageVisibilityDiagnostics(pGraphics); }
	FILE *pAtlasFlag=fopen("atlas-test","rb");
	if(pAtlasFlag) { fclose(pAtlasFlag);return AtlasDiagnostics(pGraphics); }
	FILE *pBlendFlag=fopen("blend-test","rb");
	if(pBlendFlag) { fclose(pBlendFlag);return BlendDiagnostics(pGraphics); }
	FILE *pTileFlag=fopen("tile-test","rb");
	if(pTileFlag) { fclose(pTileFlag);return CompactTileDiagnostics(pGraphics); }
	FILE *pTileBench=fopen("tile-bench","rb");
	if(pTileBench) { fclose(pTileBench);return TileBatchBenchmark(pGraphics); }
	FILE *pFlag=fopen("renderer-test","rb");
	FILE *pBenchFlag=fopen("renderer-bench","rb");
	FILE *pCacheFlag=fopen("cache-bench","rb");
	FILE *pCacheTestFlag=fopen("cache-test","rb");
	bool CacheTest=pCacheTestFlag!=NULL;if(pCacheTestFlag) fclose(pCacheTestFlag);
	FILE *pReferenceFlag=fopen("cache-reference","rb");
	bool Reference=pReferenceFlag!=NULL;if(pReferenceFlag) fclose(pReferenceFlag);
	bool CacheBench=pCacheFlag!=NULL;
	bool Bench=pBenchFlag!=NULL || CacheBench;
	if(!pFlag && !Bench && !CacheTest) return false;
	if(pFlag) fclose(pFlag);
	if(pBenchFlag) fclose(pBenchFlag);
	if(pCacheFlag) fclose(pCacheFlag);
	pText->Init();
	pText->LoadFont(NativeDefaultFontPath());
	auto Game=pGraphics->LoadTexture("game.png",IStorage::TYPE_ALL,CImageInfo::FORMAT_AUTO,0);
	auto Grass=pGraphics->LoadTexture("mapres/grass_main.png",IStorage::TYPE_ALL,CImageInfo::FORMAT_AUTO,IGraphics::TEXLOAD_ARRAY_256);
	IGraphics::CTextureHandle aBackgrounds[6],Doodads;
	if(CacheBench)
	{
		const char *apNames[]={"bg_cloud1","bg_cloud2","bg_cloud3","mountains","sun","grass_doodads"};
		for(int i=0;i<6;i++)
		{
			char aName[128];snprintf(aName,sizeof(aName),"mapres/%s.png",apNames[i]);
			aBackgrounds[i]=pGraphics->LoadTexture(aName,IStorage::TYPE_ALL,CImageInfo::FORMAT_AUTO,i==5?IGraphics::TEXLOAD_ARRAY_256:0);
		}
		Doodads=aBackgrounds[5];
	}
	u8 aMask[128*128];memset(aMask,0,sizeof(aMask));
	for(int y=16;y<100;y++) for(int x=16;x<28;x++) aMask[y*128+x]=255;
	for(int y=88;y<100;y++) for(int x=16;x<78;x++) aMask[y*128+x]=255;
	auto Mask=pGraphics->LoadTextureRaw(128,128,CImageInfo::FORMAT_ALPHA,aMask,CImageInfo::FORMAT_ALPHA,0);
	IGraphics::CTextureHandle Opacity,Dynamic;
	if(CacheTest)
	{
		Opacity=pGraphics->LoadTexture("texture-tests/opacity-pages.png",IStorage::TYPE_ALL,CImageInfo::FORMAT_AUTO,0);
		u8 aPixels[8*8*4];
		for(int i=0;i<64;i++) { aPixels[i*4]=255;aPixels[i*4+1]=0;aPixels[i*4+2]=0;aPixels[i*4+3]=255; }
		Dynamic=pGraphics->LoadTextureRaw(8,8,CImageInfo::FORMAT_RGBA,aPixels,CImageInfo::FORMAT_RGBA,0);
	}
	NativeStatus("Renderer diagnostics: START exits.\nExpected: readable white text,\nred heart, white L, green/brown tile.");
	bool Dumped=false;int Frames=0;CNativeRenderCounters Start={};int64 StartTime=0;
	while(NativeAppRunning())
	{
		hidScanInput();if(hidKeysDown()&KEY_START) break;
		// Leave the completed scene idle for optical capture. Continuously
		// thrashing the reference cache can starve the emulator's screenshot RPC.
		if(Bench && Frames>=(CacheBench?8:90)) { pGraphics->Swap();continue; }
		pGraphics->Clear(.08f,.10f,.15f);
		pGraphics->MapScreen(0,0,400,240);
		if(CacheTest)
		{
			if(Frames==1)
			{
				u8 aPixels[8*8*4];
				for(int i=0;i<64;i++) { aPixels[i*4]=0;aPixels[i*4+1]=255;aPixels[i*4+2]=0;aPixels[i*4+3]=128; }
				pGraphics->LoadTextureRawSub(Dynamic,0,0,8,8,CImageInfo::FORMAT_RGBA,aPixels);
			}
			pGraphics->BlendNormal();pGraphics->TextureSet(Opacity);pGraphics->QuadsBegin();
			IGraphics::CQuadItem Normal(8,24,256,64);pGraphics->QuadsDrawTL(&Normal,1);pGraphics->QuadsEnd();
			pGraphics->BlendNone();pGraphics->TextureSet(Opacity);pGraphics->QuadsBegin();
			IGraphics::CQuadItem Opaque(8,104,256,64);pGraphics->QuadsDrawTL(&Opaque,1);pGraphics->QuadsEnd();
			pGraphics->BlendNormal();pGraphics->TextureSet(Dynamic);pGraphics->QuadsBegin();
			IGraphics::CQuadItem Updated(288,24,64,64);pGraphics->QuadsDrawTL(&Updated,1);pGraphics->QuadsEnd();
			pGraphics->Swap();Frames++;continue;
		}
		if(Bench)
		{
			if(CacheBench)
			{
				pGraphics->BlendNormal();
				for(int i=0;i<5;i++)
				{
					pGraphics->TextureSet(aBackgrounds[i]);pGraphics->QuadsBegin();
					IGraphics::CQuadItem Quad(0,0,400,240);pGraphics->QuadsDrawTL(&Quad,1);pGraphics->QuadsEnd();
				}
				for(int Pass=0;Pass<2;Pass++)
				{
					pGraphics->TextureSet(Pass?Doodads:Grass);pGraphics->QuadsBegin();
					for(int i=1;i<=128;i++)
					{
						pGraphics->QuadsSetSubset(0,0,1,1,i);
						IGraphics::CQuadItem Tile((i%25)*16,(i/25)*16,16,16);pGraphics->QuadsDrawTL(&Tile,1);
					}
					pGraphics->QuadsEnd();
				}
				pGraphics->TextureSet(Game);pGraphics->QuadsBegin();
				IGraphics::CQuadItem Atlas(0,0,400,200);pGraphics->QuadsDrawTL(&Atlas,1);pGraphics->QuadsEnd();
			}
			// Fixed, overlapping workload; never reorder transparent geometry.
			pGraphics->TextureSet(Grass);pGraphics->QuadsBegin();
			const int aTiles[]={1,16,17,18,32,33};
			for(int y=0;y<15;y++) for(int x=0;x<25;x++)
			{
				pGraphics->QuadsSetSubset(0,0,1,1,aTiles[(x+y)%6]);
				IGraphics::CQuadItem Tile(x*16,y*16,16,16);pGraphics->QuadsDrawTL(&Tile,1);
			}
			pGraphics->QuadsEnd();pGraphics->TextureSet(Game);pGraphics->QuadsBegin();
			pGraphics->QuadsSetSubset(672.f/1024,0,736.f/1024,64.f/512);
			for(int y=0;y<8;y++) for(int x=0;x<16;x++)
			{
				IGraphics::CQuadItem Heart(x*25,y*28,20,20);pGraphics->QuadsDrawTL(&Heart,1);
			}
			pGraphics->QuadsEnd();pGraphics->Swap();Frames++;
			int Warm=CacheBench?2:30,Measured=CacheBench?6:60;
			if(Frames==Warm) { NativeGetRenderCounters(&Start);StartTime=time_get(); }
			if(Frames==Warm+Measured)
			{
				CNativeRenderCounters End;NativeGetRenderCounters(&End);
				FILE *pReport=fopen("user/render-bench-results.json","w");
				if(pReport)
				{
					fprintf(pReport,"{\n  \"frames\":%d,\n  \"cache_reference\":%s,\n  \"resident_bytes\":%d,\n  \"elapsed_ms\":%.3f",Measured,Reference?"true":"false",pGraphics->MemoryUsage(),(time_get()-StartTime)*1000.0/time_freq());
#define BENCH_FIELD(Name) fprintf(pReport,",\n  \"" #Name "\":%llu",End.Name-Start.Name)
					BENCH_FIELD(m_Draws);BENCH_FIELD(m_Vertices);BENCH_FIELD(m_DataFlushCalls);BENCH_FIELD(m_DataFlushBytes);
					BENCH_FIELD(m_Uploads);BENCH_FIELD(m_Evictions);BENCH_FIELD(m_Splits);BENCH_FIELD(m_FastQuads);BENCH_FIELD(m_ClippedTriangles);
					BENCH_FIELD(m_EmptySkips);BENCH_FIELD(m_RgbUploads);
#undef BENCH_FIELD
					fprintf(pReport,"\n}\n");fclose(pReport);
				}
			}
			continue;
		}
		pText->TextColor(1,1,1,1);
		pText->Text(0,10,6,16,"Teeworlds ABC abc 0123456789",380,false);
		pGraphics->TextureSet(Game);
		pGraphics->QuadsBegin();
		IGraphics::CQuadItem Full(8,36,256,128);
		pGraphics->QuadsDrawTL(&Full,1);
		pGraphics->QuadsSetSubset(672.f/1024,0,736.f/1024,64.f/512);
		IGraphics::CQuadItem Heart(280,36,48,48);
		pGraphics->QuadsDrawTL(&Heart,1);
		pGraphics->QuadsEnd();
		pGraphics->TextureSet(Grass);
		pGraphics->QuadsBegin();
		pGraphics->QuadsSetSubset(0,0,1,1,16);
		IGraphics::CQuadItem Tile(336,36,56,56);
		pGraphics->QuadsDrawTL(&Tile,1);
		pGraphics->QuadsEnd();
		pGraphics->TextureSet(Mask);
		pGraphics->QuadsBegin();
		IGraphics::CQuadItem L(270,95,100,100);
		pGraphics->QuadsDrawTL(&L,1);
		pGraphics->QuadsEnd();
		pText->Text(0,10,175,14,"Font test: Mario Luigi SERVER",380,false);
		pText->Text(0,10,198,12,"A: connect  B: back  START: pause",380,false);
		pGraphics->Swap();
		if(!Dumped) { NativeDumpAlphaDiagnostics();Dumped=true; }
	}
	pGraphics->UnloadTexture(&Game);pGraphics->UnloadTexture(&Mask);pGraphics->UnloadTexture(&Grass);
	return true;
}
