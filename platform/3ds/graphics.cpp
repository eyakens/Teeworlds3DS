#include <3ds.h>
#include <citro3d.h>
#include <base/math.h>
#include <base/system.h>
#include <base/tl/threading.h>
#include <engine/graphics.h>
#include <engine/storage.h>
#include <engine/shared/config.h>
#include <math.h>
#include <string.h>
#include <stdlib.h>
#include <malloc.h>
#include <pnglite.h> // Independent original decoder used only by developer tests.
#include <stdio.h>
#include <zlib.h>
#include "platform.h"
#include "map_texture.h"
#include <engine/map.h>
#include <game/mapitems.h>
#include "vertex_shbin.h"
#include "texture_geometry.h"
#include "png_reader.h"
#include "texture_backing.h"
#include "texture_alpha.h"
#include "texture_lru.h"
#include "texture_binding.h"
#include "deferred_frame.h"
#include "display_fence.h"

namespace
{
static CNativeRenderCounters s_Counters={};
static float s_RenderFps;
struct CVertex { float x, y, u, v; u32 color; };
struct CTexturePart
{
	C3D_Tex m_Tex;
	int m_X,m_Y,m_Width,m_Height;
	float m_InvWidth,m_InvHeight;
	unsigned m_LastUse,m_LastFrame;
	bool m_Resident;
	CTextureAlpha m_Alpha;
	CTexturePart *m_pPrev,*m_pNext;
	u8 *m_pBacking;
	uLongf m_BackingSize;
};
struct CTexture
{
	CTexturePart *m_pParts;
	int m_NumParts;
	int m_Width, m_Height, m_Format;
	int m_PageSize;
	u8 *m_pBacking;
	uLongf m_BackingSize;
	unsigned m_LastUse,m_LastFrame;
	bool m_Used, m_Retired,m_Resident,m_Compressed,m_ArrayTiles,m_PartBacking;
};

// Keep CPU image rows top-down. EmitTriangle already converts V for PICA;
// flipping the stored rows as well reverses atlases and breaks glyph selection.
static size_t MortonOffset(int x, int y, int Width)
{
	unsigned M = (x&1) | ((y&1)<<1) | ((x&2)<<1) | ((y&2)<<2) | ((x&4)<<2) | ((y&4)<<3);
	return ((y/8)*(Width/8) + x/8)*64 + M;
}
static int NextPower(int Value) { int N = 8; while(N < Value) N *= 2; return N; }
static void TextureFailure(const char *pStage,const char *pName,unsigned long Bytes=0)
{
	struct mallinfo Info=mallinfo();
	dbg_msg("3ds/texture","FAILED %s: '%s' requested=%lu heap used=%lu free chunks=%lu linear free=%lu",
		pStage,pName,Bytes,(unsigned long)Info.uordblks,(unsigned long)Info.fordblks,(unsigned long)linearSpaceFree());
}
static u32 Color(float r, float g, float b, float a)
{
	return (u32)(clamp(r,0.f,1.f)*255.f) | ((u32)(clamp(g,0.f,1.f)*255.f)<<8) |
		((u32)(clamp(b,0.f,1.f)*255.f)<<16) | ((u32)(clamp(a,0.f,1.f)*255.f)<<24);
}

class CGraphics3DS : public IEngineGraphics
{
	struct CTextureRead
	{
		CGraphics3DS *m_pGraphics;
		int m_Slot,m_Flags,m_Cols;
		CTwTextureEncoder m_aEncoders[16];
	};
	struct CMapRead { CTextureRead m_Read;u8 *m_pRow;unsigned m_RowBytes,m_Filled;int m_Width,m_Height,m_Channels,m_Row; };
	enum { MAX_TEXTURES = 4096, MAX_VERTICES = 131072, TEXTURE_PAGE = 256 };
	CTexture m_aTextures[MAX_TEXTURES];
	struct CTextureProfile { unsigned m_Draws,m_Vertices,m_ClippedCandidates,m_GroupedQuads; };
	CTextureProfile *m_pTextureProfile=nullptr; // Developer flag only; no production allocation.
	CTextureLru<CTexturePart> m_Lru;
	IStorage *m_pStorage;
	C3D_RenderTarget *m_pTarget;
	DVLB_s *m_pShader;
	shaderProgram_s m_Program;
	CVertex *m_pVertices;
	CVertex *m_pVertexAllocation=nullptr;
	CNativeDrawCommand *m_pCommands=nullptr;
	CNativeFrameArena m_Arena;
	enum { COMMAND_CAPACITY=2048 };
	int m_NumCommands=0,m_CommandCapacity=COMMAND_CAPACITY,m_VertexCapacity=MAX_VERTICES;
	bool m_Deferred=true,m_Recording=false,m_Replaying=false,m_GpuHasDraws=false;
	bool m_ScheduleReference=false,m_OutputLinked=false;
	bool m_RenderAhead=false,m_PresentPending=false;
	unsigned long long m_AheadRenders=0,m_AheadPresents=0;
	float m_AheadCpuMs=0,m_AheadGpuMs=0;
	unsigned long long m_PresentSkips=0,m_PresentWaits=0,m_PresentWakeups=0;
	float m_aAppliedScreen[4]={};
	bool m_AppliedProjection=false;
	long long m_RecordBegan=0;
	unsigned long long m_DeferredVertices=0,m_Replays=0,m_CommandDrains=0,m_VertexDrains=0,m_MutationFences=0;
	int m_ProjectionUniform, m_NumVertices, m_BatchStart, m_Texture, m_WhiteTexture, m_Part;
	int m_Blend, m_WrapU, m_WrapV, m_Drawing, m_Memory;
	int m_SubsetIndex=-1;
	bool m_Initialized, m_InFrame, m_Clip;
	int m_ClipX=0, m_ClipY=0, m_ClipW=0, m_ClipH=0;
	float m_aScreen[4], m_aU[4], m_aV[4], m_Rotation;
	u32 m_aColors[4];
	unsigned m_FrameSerial=0,m_UseSerial=0;
	int64 m_LastStatsTick=0;
	int m_StatsFrames=0;
	int m_FlushedVertices=0;
	int64 m_FpsTick=0;
	int m_FpsFrames=0;
	bool m_ProjectionDirty=true;
	bool m_CacheReference=false;
	bool m_PerfReference=false;
	bool m_BindReference=false;
	bool m_QuadPageReference=false;
	CNativeTextureBinding m_TextureBinding;
	int m_AppliedBlend=-1,m_AppliedFormat=-1,m_AppliedClip=-1;
	int m_aAppliedScissor[4]={};
	CNativeRenderCounters m_LastCounters={};
	static const int TEXTURE_BUDGET=26*1024*1024;
	int m_TextureBudget=TEXTURE_BUDGET;
	void FlushVertexCache()
	{
		// Every texture upload already calls C3D_TexFlush. Flush only new CPU
		// vertices once per submission, not once per batch or the whole 32 MiB
		// linear heap. GX_CMDLIST_FLUSH explicitly flushes GPU commands too.
		if(m_NumVertices>m_FlushedVertices)
		{
			CNativeFrameStageScope Stage(NATIVE_STAGE_VERTEX_FLUSH);
			size_t Bytes=(m_NumVertices-m_FlushedVertices)*sizeof(CVertex);
			GSPGPU_FlushDataCache(m_pVertices+m_FlushedVertices,Bytes);
			s_Counters.m_DataFlushCalls++;s_Counters.m_DataFlushBytes+=Bytes;
			m_FlushedVertices=m_NumVertices;
		}
	}
	void EndSubmission()
	{
		m_TextureBinding.Invalidate();
		FlushVertexCache();
		// FrameBegin has joined the previous GPU queue, including its swap
		// callback. Delay only the upcoming display transfer, not CPU replay.
		// A detached partial submission never writes either LCD framebuffer.
		if(!m_ScheduleReference && m_OutputLinked)
		{
			int64 WaitBegan=time_get();
			unsigned Wakeups;
			{
				CNativeFrameStageScope Stage(NATIVE_STAGE_VBLANK);
				Wakeups=NativeWaitForDisplayLatch(
					[]() { return gspIsPresentPending(GFX_TOP); },
					[]() { gspWaitForVBlank0(); });
			}
			NativeFrameGpuWait(WaitBegan,time_get());
			if(Wakeups) { ++m_PresentWaits;m_PresentWakeups+=Wakeups; }
			else ++m_PresentSkips;
		}
		{ CNativeFrameStageScope Stage(NATIVE_STAGE_SUBMIT);C3D_FrameEnd(GX_CMDLIST_FLUSH); }
	}
	void LinkOutput()
	{
		C3D_RenderTargetSetOutput(m_pTarget,GFX_TOP,GFX_LEFT,
			GX_TRANSFER_FLIP_VERT(0)|GX_TRANSFER_OUT_TILED(0)|GX_TRANSFER_RAW_COPY(0)|
			GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8)|GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB8)|
			GX_TRANSFER_SCALING(GX_TRANSFER_SCALE_NO));
		m_OutputLinked=true;
	}
	void CompletePendingPresent()
	{
		if(!m_PresentPending) return;
		dbg_assert(!m_InFrame,"pending render must finish before opening another draw frame");
		int64 WaitBegan=time_get();
		{ CNativeFrameStageScope Stage(NATIVE_STAGE_QUEUE_WAIT);C3D_FrameBegin(0); }
		NativeFrameGpuWait(WaitBegan,time_get());
		// Capture the completed DRAW queue timing before the copy-only queue
		// overwrites Citro3D's most-recent timing counters.
		m_AheadGpuMs=C3D_GetDrawingTime();
		LinkOutput();C3D_FrameDrawOn(m_pTarget);
		// EndSubmission retains the real LCD-latch guard before the transfer.
		// This frame has no draws. Its source target must not be overwritten
		// until the following blocking FrameBegin has joined the transfer.
		EndSubmission();
		m_PresentPending=false;++m_AheadPresents;
	}
	void QueueRenderAhead()
	{
		dbg_assert(m_InFrame && !m_PresentPending,"only one unpresented complete scene is permitted");
		C3D_RenderTargetDetachOutput(m_pTarget);m_OutputLinked=false;
		EndSubmission(); // Start GPU rendering NOW, without an LCD wait/transfer.
		m_AheadCpuMs=C3D_GetProcessingTime();
		m_PresentPending=true;++m_AheadRenders;
	}
	void SubmitWithoutPresent()
	{
		// A cache upload is not a completed game frame. Do not display a partial
		// scene when waiting for GPU references to become safe to evict.
		C3D_RenderTargetDetachOutput(m_pTarget);
		m_OutputLinked=false;
		EndSubmission();
		int64 WaitBegan=time_get();
		{ CNativeFrameStageScope Stage(NATIVE_STAGE_QUEUE_WAIT);C3D_FrameBegin(0); }
		int64 WaitEnded=time_get();NativeFrameGpuWait(WaitBegan,WaitEnded);s_Counters.m_CacheWaitTicks+=WaitEnded-WaitBegan;
		LinkOutput();
		C3D_FrameDrawOn(m_pTarget);
		++m_FrameSerial;
		m_AppliedBlend=m_AppliedFormat=m_AppliedClip=-1;
		m_AppliedProjection=false;m_GpuHasDraws=false;
		s_Counters.m_Splits++;
	}

	void DropResident(CTexturePart &Part)
	{
		if(!Part.m_Resident) return;
		m_TextureBinding.Invalidate();
		m_Lru.Remove(Part);m_Memory-=Part.m_Tex.size;
		C3D_TexDelete(&Part.m_Tex);Part.m_Resident=false;
	}
	void TouchResident(CTexturePart &Part)
	{
		m_Lru.Touch(Part);Part.m_LastUse=++m_UseSerial;Part.m_LastFrame=m_FrameSerial;
	}
	int GpuPixelBytes(const CTexture &Tex,const CTexturePart &Part) const
	{
		if(Tex.m_Format==CImageInfo::FORMAT_ALPHA) return 1;
		if(m_CacheReference) return 4;
		// RGB8 is lossless only for constant-255 alpha, and without padding:
		// RGBA's transparent padded border must not become opaque black.
		bool Opaque=Tex.m_Format==CImageInfo::FORMAT_RGB || Part.m_Alpha.Opaque();
		return Opaque && NextPower(Part.m_Width)==Part.m_Width && NextPower(Part.m_Height)==Part.m_Height?3:4;
	}
	bool InvisiblePage(const CTexturePart &Part) const
	{
		// BlendNone must retain alpha-zero RGB writes. An empty page can be
		// discarded only when source alpha actually multiplies the RGB output.
		return !m_CacheReference && m_Blend!=0 && Part.m_Alpha.Empty();
	}
	void InvalidateAlpha(CTexture &Tex,CTexturePart &Part)
	{
		Part.m_Alpha.Unknown();
		if(Tex.m_Format==CImageInfo::FORMAT_RGBA && Part.m_Resident && Part.m_Tex.fmt==GPU_RGB8)
		{
			// A dynamic update may introduce transparency. Finish GPU users before
			// discarding RGB8; re-upload as RGBA8 instead of losing the new alpha.
			if(m_InFrame) SubmitWithoutPresent();else WaitForIdle();
			DropResident(Part);
		}
	}
	void ReleaseResident(CTexture &Tex)
	{
		for(int j=0;j<Tex.m_NumParts;j++)
		{
			DropResident(Tex.m_pParts[j]);
		}
		Tex.m_Resident=false;
	}
	bool EvictOne(CTexturePart *pProtected)
	{
		CTexturePart *pOld=m_Lru.m_pHead;
		while(pOld && (pOld==pProtected || pOld->m_LastFrame==m_FrameSerial)) pOld=pOld->m_pNext;
		if(!pOld) return false;
		DropResident(*pOld);
		s_Counters.m_Evictions++;
		return true;
	}
	bool EnsureResident(CTexture &Tex,int PartIndex)
	{
		dbg_assert(m_InFrame,"residency changes require an owned, fenced GPU frame");
		CTexturePart &Part=Tex.m_pParts[PartIndex];
		if(Part.m_Resident) { TouchResident(Part);return true; }
		int Bpp=Tex.m_Format==CImageInfo::FORMAT_ALPHA?1:Tex.m_Format==CImageInfo::FORMAT_RGB?3:4;
		int GpuBpp=GpuPixelBytes(Tex,Part);
		int Need=NextPower(Part.m_Width)*NextPower(Part.m_Height)*GpuBpp;
		if(Need>m_TextureBudget) { dbg_msg("3ds/cache","texture exceeds GPU cache budget");return false; }
		auto Reuse=[&]() -> bool {
			if(m_PerfReference) return false;
			for(CTexturePart *pOld=m_Lru.m_pHead;pOld;pOld=pOld->m_pNext)
			{
				if(pOld==&Part || pOld->m_LastFrame==m_FrameSerial || pOld->m_Tex.width!=NextPower(Part.m_Width) || pOld->m_Tex.height!=NextPower(Part.m_Height) || pOld->m_Tex.fmt!=(GpuBpp==1?GPU_A8:GpuBpp==3?GPU_RGB8:GPU_RGBA8)) continue;
				// Commands referencing this allocation have completed. Transfer
				// ownership, retaining both pages' original compressed CPU backing.
				m_TextureBinding.Invalidate();
				m_Lru.Remove(*pOld);Part.m_Tex=pOld->m_Tex;mem_zero(&pOld->m_Tex,sizeof(pOld->m_Tex));pOld->m_Resident=false;
				s_Counters.m_Evictions++;s_Counters.m_Reuses++;return true;
			}
			return false;
		};
		bool Reused=m_Memory+Need>m_TextureBudget && Reuse();
		while(!Reused && m_Memory+Need>m_TextureBudget)
		{
			if(!EvictOne(&Part))
			{
				// Every candidate is referenced by this frame's GPU commands. Submit
				// those commands and wait, preserving both framebuffer and CPU vertices.
				SubmitWithoutPresent();
			}
		}
		int Attempts=0;
		while(!Reused && !C3D_TexInit(&Part.m_Tex,NextPower(Part.m_Width),NextPower(Part.m_Height),GpuBpp==1?GPU_A8:GpuBpp==3?GPU_RGB8:GPU_RGBA8))
		{
			s_Counters.m_AllocRetries++;
			if(Reuse()) { Reused=true;break; }
			// The linear heap can be fragmented even when total free memory is
			// sufficient. Reclaim additional pages and retry instead of hiding art.
			if(++Attempts>MAX_TEXTURES)
			{ dbg_msg("3ds/cache","GPU page allocation failed after reclamation");return false; }
			if(!EvictOne(&Part))
			{
				SubmitWithoutPresent();
				if(!EvictOne(&Part))
				{ dbg_msg("3ds/cache","no GPU pages can be reclaimed");return false; }
			}
		}
		mem_zero(Part.m_Tex.data,Part.m_Tex.size);
		C3D_TexSetFilter(&Part.m_Tex,GPU_LINEAR,GPU_LINEAR);
		if(!Reused) m_Memory+=Part.m_Tex.size;
		Part.m_Resident=true;
		int64 DecodeBegan=time_get();
		u8 *pRaw=Tex.m_PartBacking?Part.m_pBacking:Tex.m_pBacking;
		if(Tex.m_Compressed)
		{
			uLongf Size=Tex.m_PartBacking?(uLongf)Part.m_Width*Part.m_Height*Bpp:(uLongf)Tex.m_Width*Tex.m_Height*Bpp;
			uLongf Expected=Size;
			pRaw=(u8 *)malloc(Size);
			if(!pRaw || uncompress(pRaw,&Size,Tex.m_PartBacking?Part.m_pBacking:Tex.m_pBacking,Tex.m_PartBacking?Part.m_BackingSize:Tex.m_BackingSize)!=Z_OK || Size!=Expected)
			{
				TextureFailure("GPU page decode","cached texture",Expected);
				free(pRaw);DropResident(Part);
				return false;
			}
		}
		s_Counters.m_DecodeTicks+=time_get()-DecodeBegan;
		int64 UploadBegan=time_get();
		if(Tex.m_PartBacking) UploadPart(Part,0,0,Part.m_Width,Part.m_Height,Tex.m_Format,pRaw,Part.m_Width);
		else UploadPart(Part,0,0,Part.m_Width,Part.m_Height,Tex.m_Format,pRaw+((size_t)Part.m_Y*Tex.m_Width+Part.m_X)*Bpp,Tex.m_Width);
		s_Counters.m_UploadTicks+=time_get()-UploadBegan;
		if(Tex.m_Compressed) free(pRaw);
		TouchResident(Part);
		s_Counters.m_Uploads++;
		if(GpuBpp==3) s_Counters.m_RgbUploads++;
		return true;
	}

	void CollectTextures()
	{
		for(int i = 0; i < MAX_TEXTURES; i++)
			if(m_aTextures[i].m_Retired)
			{
				ReleaseResident(m_aTextures[i]);
				for(int j=0;j<m_aTextures[i].m_NumParts;j++) free(m_aTextures[i].m_pParts[j].m_pBacking);
				free(m_aTextures[i].m_pParts);
				free(m_aTextures[i].m_pBacking);
				mem_zero(&m_aTextures[i], sizeof(CTexture));
			}
	}
	CNativeDrawState CaptureState() const
	{
		CNativeDrawState State;
		State.m_Texture=m_Texture;State.m_Part=m_Part;State.m_Blend=m_Blend;State.m_WrapU=m_WrapU;State.m_WrapV=m_WrapV;
		State.m_Clip=m_Clip;State.m_ClipX=m_ClipX;State.m_ClipY=m_ClipY;State.m_ClipW=m_ClipW;State.m_ClipH=m_ClipH;
		mem_copy(State.m_aScreen,m_aScreen,sizeof(m_aScreen));return State;
	}
	void ApplyState(const CNativeDrawState &State)
	{
		m_Texture=State.m_Texture;m_Part=State.m_Part;m_Blend=State.m_Blend;m_WrapU=State.m_WrapU;m_WrapV=State.m_WrapV;
		m_Clip=State.m_Clip;m_ClipX=State.m_ClipX;m_ClipY=State.m_ClipY;m_ClipW=State.m_ClipW;m_ClipH=State.m_ClipH;
		mem_copy(m_aScreen,State.m_aScreen,sizeof(m_aScreen));
		m_ProjectionDirty=!m_AppliedProjection || mem_comp(m_aScreen,m_aAppliedScreen,sizeof(m_aScreen))!=0;
	}
	void BeginFrame()
	{
		if(m_Recording) return;
		m_TextureBinding.Invalidate();
		m_Recording=true;
		m_pVertices=m_pVertexAllocation+(m_Deferred?m_Arena.NextOffset():0);
		m_NumVertices=m_BatchStart=m_FlushedVertices=m_NumCommands=0;
		m_RecordBegan=NativeFrameStageBegin();
		if(!m_Deferred) BeginGpuFrame();
	}
	void BeginGpuFrame()
	{
		if(m_InFrame) return;
		if(m_RecordBegan) { NativeFrameStageEnd(NATIVE_STAGE_CPU_RECORD,m_RecordBegan);m_RecordBegan=0; }
		CompletePendingPresent();
		m_TextureBinding.Invalidate();
		int64 WaitBegan=time_get();
		// The reference retains the old unconditional next-VBlank wait.
		// Both paths MUST join GPU users before native state/resource changes.
		if(m_ScheduleReference)
		{ CNativeFrameStageScope Stage(NATIVE_STAGE_VBLANK);C3D_FrameSync(); }
		{ CNativeFrameStageScope Stage(NATIVE_STAGE_QUEUE_WAIT);C3D_FrameBegin(0); }
		NativeFrameGpuWait(WaitBegan,time_get());
		++m_FrameSerial;
		CollectTextures(); // FrameBegin waits until the previous GPU work is complete.
		m_InFrame = true;
		C3D_FrameDrawOn(m_pTarget);
		C3D_BindProgram(&m_Program);
		C3D_CullFace(GPU_CULL_NONE);
		C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR);
		C3D_AlphaTest(false, GPU_ALWAYS, 0);
		C3D_AttrInfo *pAttr = C3D_GetAttrInfo();
		AttrInfo_Init(pAttr);
		AttrInfo_AddLoader(pAttr, 0, GPU_FLOAT, 2);
		AttrInfo_AddLoader(pAttr, 1, GPU_FLOAT, 2);
		AttrInfo_AddLoader(pAttr, 2, GPU_UNSIGNED_BYTE, 4);
		C3D_BufInfo *pBuf = C3D_GetBufInfo();
		BufInfo_Init(pBuf);
		BufInfo_Add(pBuf, m_pVertices, sizeof(CVertex), 3, 0x210);
		for(int i = 0; i < 6; i++) C3D_TexEnvInit(C3D_GetTexEnv(i));
		C3D_TexEnv *pEnv = C3D_GetTexEnv(0);
		C3D_TexEnvSrc(pEnv, C3D_Both, GPU_TEXTURE0, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR);
		C3D_TexEnvFunc(pEnv, C3D_Both, GPU_MODULATE);
		m_AppliedBlend=m_AppliedFormat=m_AppliedClip=-1;
		m_AppliedProjection=false;m_GpuHasDraws=false;
	}
	void DrawRange(int First,int Count)
	{
		dbg_assert(m_InFrame && Count>0,"GPU draw must own an open submission");
		// Dense maps can exhaust commands before the vertex arena. Leave room
		// for one draw/state update and FrameEnd; never present a partial scene.
		// Shared by reference and optimized paths, so neither needs dropped art.
		u32 CommandSize,CommandUsed;GPUCMD_GetBuffer(NULL,&CommandSize,&CommandUsed);
		// C3D_GetCmdBufUsage reports the last submitted list, not live usage.
		if(CommandSize && CommandUsed>CommandSize*3/4) SubmitWithoutPresent();
		if(m_ProjectionDirty || !m_AppliedProjection || mem_comp(m_aScreen,m_aAppliedScreen,sizeof(m_aScreen))!=0)
		{
			C3D_Mtx Projection;
			Mtx_OrthoTilt(&Projection, m_aScreen[0], m_aScreen[2], m_aScreen[3], m_aScreen[1], -1.f, 1.f, true);
			C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, m_ProjectionUniform, &Projection);
			m_ProjectionDirty=false;
			mem_copy(m_aAppliedScreen,m_aScreen,sizeof(m_aScreen));m_AppliedProjection=true;
		}
		CTexture &Tex = m_aTextures[m_Texture >= 0 && m_aTextures[m_Texture].m_Used ? m_Texture : m_WhiteTexture];
		dbg_assert(Tex.m_Used && m_Part>=0 && m_Part<Tex.m_NumParts,"queued texture lifetime/part invariant");
		if(!EnsureResident(Tex,m_Part)) return;
		C3D_Tex &NativeTex=Tex.m_pParts[m_Part].m_Tex;
		int AlphaFormat=Tex.m_Format==CImageInfo::FORMAT_ALPHA?1:0;
		if(m_PerfReference || m_AppliedFormat!=AlphaFormat)
		{
			// GetTexEnv itself dirties the native state; do not call it when
			// retaining the already applied format.
			C3D_TexEnv *pEnv=C3D_GetTexEnv(0);
			if(AlphaFormat)
			{
				C3D_TexEnvSrc(pEnv,C3D_RGB,GPU_PRIMARY_COLOR);
				C3D_TexEnvFunc(pEnv,C3D_RGB,GPU_REPLACE);
			}
			else
			{
				C3D_TexEnvSrc(pEnv,C3D_RGB,GPU_TEXTURE0,GPU_PRIMARY_COLOR);
				C3D_TexEnvFunc(pEnv,C3D_RGB,GPU_MODULATE);
			}
			m_AppliedFormat=AlphaFormat;
		}
		C3D_TexSetWrap(&NativeTex, Tex.m_NumParts==1 && m_WrapU == WRAP_REPEAT ? GPU_REPEAT : GPU_CLAMP_TO_EDGE,
			Tex.m_NumParts==1 && m_WrapV == WRAP_REPEAT ? GPU_REPEAT : GPU_CLAMP_TO_EDGE);
		if(m_PerfReference || m_BindReference || !m_TextureBinding.Matches(&NativeTex,NativeTex.param))
		{
			C3D_TexBind(0,&NativeTex);
			m_TextureBinding.Store(&NativeTex,NativeTex.param);
			s_Counters.m_TexBinds++;
		}
		else s_Counters.m_TexBindSkips++;
		// Match 0.7's backend: RGBA and untextured draws use source ONE;
		// RGB and ALPHA textures use ordinary source-alpha blending.
		bool Premultiplied=m_Texture<0 || !m_aTextures[m_Texture].m_Used || Tex.m_Format==CImageInfo::FORMAT_RGBA;
		int BlendKey=m_Blend*2+(Premultiplied?1:0);
		if(m_PerfReference || m_AppliedBlend!=BlendKey)
		{
			if(m_Blend == 0)
				C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ZERO, GPU_ONE, GPU_ZERO);
			else
				C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, Premultiplied?GPU_ONE:GPU_SRC_ALPHA,
					m_Blend == 2 ? GPU_ONE : GPU_ONE_MINUS_SRC_ALPHA, GPU_ONE, GPU_ONE_MINUS_SRC_ALPHA);
			m_AppliedBlend=BlendKey;
		}
		// Top-screen render targets are rotated 90 degrees by the display transfer.
		if(m_PerfReference || m_AppliedClip!=(int)m_Clip || (m_Clip && (m_aAppliedScissor[0]!=m_ClipX || m_aAppliedScissor[1]!=m_ClipY || m_aAppliedScissor[2]!=m_ClipW || m_aAppliedScissor[3]!=m_ClipH)))
		{
			if(m_Clip) C3D_SetScissor(GPU_SCISSOR_NORMAL,240-(m_ClipY+m_ClipH),400-(m_ClipX+m_ClipW),240-m_ClipY,400-m_ClipX);
			else C3D_SetScissor(GPU_SCISSOR_DISABLE,0,0,240,400);
			m_AppliedClip=m_Clip;m_aAppliedScissor[0]=m_ClipX;m_aAppliedScissor[1]=m_ClipY;m_aAppliedScissor[2]=m_ClipW;m_aAppliedScissor[3]=m_ClipH;
		}
		C3D_DrawArrays(GPU_TRIANGLES, First, Count);m_GpuHasDraws=true;
		if(m_pTextureProfile)
		{
			auto &Profile=m_pTextureProfile[&Tex-m_aTextures];
			Profile.m_Draws++;Profile.m_Vertices+=Count;
		}
		s_Counters.m_Draws++;s_Counters.m_Vertices+=Count;
	}
	void GpuClear(unsigned Color)
	{
		if(m_GpuHasDraws)
		{
			// Order mid-frame clears after prior draws, with explicitly flushed
			// vertices. FrameSplit alone does not present or rewind the arena.
			FlushVertexCache();C3D_FrameSplit(GX_CMDLIST_FLUSH);m_GpuHasDraws=false;
		}
		C3D_RenderTargetClear(m_pTarget,C3D_CLEAR_COLOR,Color,0);
	}
	void DrainCommands()
	{
		if(!m_NumCommands) return;
		CNativeFrameStageScope Stage(NATIVE_STAGE_REPLAY);
		CNativeDrawState Saved=CaptureState();
		m_Replaying=true;BeginGpuFrame();m_Replays++;
		for(int i=0;i<m_NumCommands;i++)
		{
			const auto &Command=m_pCommands[i];
			if(!Command.m_Count) GpuClear(Command.m_Clear);
			else { ApplyState(Command.m_State);DrawRange(Command.m_First,Command.m_Count); }
		}
		m_NumCommands=0;m_Replaying=false;ApplyState(Saved);
	}
	void QueueCommand(const CNativeDrawCommand &Command)
	{
		if(m_NumCommands==m_CommandCapacity) { m_CommandDrains++;DrainCommands(); }
		dbg_assert(m_NumCommands<m_CommandCapacity,"bounded draw queue overflow");
		m_pCommands[m_NumCommands++]=Command;
	}
	void Flush()
	{
		if(!m_Recording || m_NumVertices==m_BatchStart) return;
		if(m_Deferred && !m_Replaying)
		{
			CNativeDrawCommand Command={};
			Command.m_State=CaptureState();
			if(Command.m_State.m_Texture<0 || Command.m_State.m_Texture>=MAX_TEXTURES || !m_aTextures[Command.m_State.m_Texture].m_Used)
			{ Command.m_State.m_Texture=m_WhiteTexture;Command.m_State.m_Part=0; }
			Command.m_First=m_BatchStart;Command.m_Count=m_NumVertices-m_BatchStart;
			QueueCommand(Command);
		}
		else DrawRange(m_BatchStart,m_NumVertices-m_BatchStart);
		m_BatchStart=m_NumVertices;
	}
	void ResourceBarrier()
	{
		// All earlier logical users must be replayed before changing CPU backing
		// or retiring a slot; then GPU users must finish before native tex writes.
		Flush();DrainCommands();m_MutationFences++;
		if(m_InFrame) SubmitWithoutPresent();else WaitForIdle();
	}
	void ReserveVertices(int Count)
	{
		BeginFrame();
		if(m_NumVertices+Count > m_VertexCapacity)
		{
			// Submit and wait rather than dropping geometry or overwriting in-flight vertices.
			Flush();DrainCommands();BeginGpuFrame();m_VertexDrains++;
			SubmitWithoutPresent();
			m_NumVertices=m_BatchStart=m_FlushedVertices=0;
		}
		if(m_Deferred && !m_InFrame) m_DeferredVertices+=Count;
	}
	void EmitTriangle(const CClipVertex *pTriangle,int Part,int RepeatU,int RepeatV)
	{
		CTexture &Tex=m_aTextures[m_Texture>=0 && m_aTextures[m_Texture].m_Used?m_Texture:m_WhiteTexture];
		if(InvisiblePage(Tex.m_pParts[Part])) { s_Counters.m_EmptySkips++;return; }
		float Xmin=min(pTriangle[0].x,min(pTriangle[1].x,pTriangle[2].x)),Xmax=max(pTriangle[0].x,max(pTriangle[1].x,pTriangle[2].x));
		float Ymin=min(pTriangle[0].y,min(pTriangle[1].y,pTriangle[2].y)),Ymax=max(pTriangle[0].y,max(pTriangle[1].y,pTriangle[2].y));
		if(Xmax<m_aScreen[0] || Xmin>m_aScreen[2] || Ymax<m_aScreen[1] || Ymin>m_aScreen[3]) return;
		if(m_Part!=Part) { Flush();m_Part=Part; }
		ReserveVertices(3);
		CTexturePart &Tile=Tex.m_pParts[Part];
		for(int i=0;i<3;i++)
		{
			const CClipVertex &In=pTriangle[i];
			CVertex &V = m_pVertices[m_NumVertices++];
			V.x=In.x;V.y=In.y;
			V.u=((In.u-RepeatU)*Tex.m_Width-Tile.m_X)*Tile.m_InvWidth;
			V.v=1.f-((In.v-RepeatV)*Tex.m_Height-Tile.m_Y)*Tile.m_InvHeight;
			V.color=Color(In.r,In.g,In.b,In.a);
		}
	}
	void Emit(const float *pX,const float *pY,const int *pCorner)
	{
		CTexture &Tex=m_aTextures[m_Texture>=0 && m_aTextures[m_Texture].m_Used?m_Texture:m_WhiteTexture];
		static const int aIndices[]={0,1,2,0,2,3};
		float X0=pX[0],X1=pX[0],Y0=pY[0],Y1=pY[0];
		float U0=m_aU[0],U1=m_aU[0],V0=m_aV[0],V1=m_aV[0];
		for(int i=1;i<4;i++)
		{
			X0=min(X0,pX[i]);X1=max(X1,pX[i]);Y0=min(Y0,pY[i]);Y1=max(Y1,pY[i]);
			U0=min(U0,m_aU[i]);U1=max(U1,m_aU[i]);V0=min(V0,m_aV[i]);V1=max(V1,m_aV[i]);
		}
		if(X1<m_aScreen[0] || X0>m_aScreen[2] || Y1<m_aScreen[1] || Y0>m_aScreen[3]) return;
		int Part=-1;
		if(Tex.m_NumParts==1) Part=0;
		else if(Tex.m_ArrayTiles && m_SubsetIndex>=0 && m_SubsetIndex<256) Part=m_SubsetIndex;
		else if(!Tex.m_ArrayTiles) Part=TextureSinglePage(U0,V0,U1,V1,Tex.m_Width,Tex.m_Height,Tex.m_PageSize,Tex.m_PageSize);
		if(Part>=0)
		{
			if(InvisiblePage(Tex.m_pParts[Part])) { s_Counters.m_EmptySkips++;return; }
			if(m_Part!=Part) { Flush();m_Part=Part; }
			ReserveVertices(6);
			const CTexturePart &Tile=Tex.m_pParts[Part];
			CVertex aQuad[4];
			for(int i=0;i<4;i++)
			{
				int C=pCorner[i];CVertex &Vertex=aQuad[i];
				Vertex.x=pX[i];Vertex.y=pY[i];Vertex.color=m_aColors[C];
				Vertex.u=(m_aU[C]*Tex.m_Width-Tile.m_X)*Tile.m_InvWidth;
				Vertex.v=1.f-(m_aV[C]*Tex.m_Height-Tile.m_Y)*Tile.m_InvHeight;
			}
			for(int i=0;i<6;i++) m_pVertices[m_NumVertices++]=aQuad[aIndices[i]];
			s_Counters.m_FastQuads++;return;
		}
		struct CTriangle
		{
			CClipVertex m_aVertices[3];
			float m_Umin,m_Umax,m_Vmin,m_Vmax;
			int m_FirstU,m_LastU,m_FirstV,m_LastV;
			bool m_Valid=false;
		} aTriangles[2];
		for(int t=0;t<2;t++)
		{
			auto &Info=aTriangles[t];CClipVertex *Triangle=Info.m_aVertices;
			for(int j=0;j<3;j++)
			{
				int P=aIndices[t*3+j],C=pCorner[P];u32 Clr=m_aColors[C];
				Triangle[j]={pX[P],pY[P],m_aU[C],m_aV[C],(Clr&255)/255.f,((Clr>>8)&255)/255.f,((Clr>>16)&255)/255.f,(Clr>>24)/255.f};
			}
			if(Tex.m_NumParts==1) { EmitTriangle(Triangle,0,0,0);continue; }
			// Tile arrays already identify exactly one tile. Cache that tile alone,
			// rather than keeping a complete 4 MiB atlas resident or testing all
			// 256 UV regions for every visible map tile.
			if(Tex.m_ArrayTiles && m_SubsetIndex>=0 && m_SubsetIndex<256)
			{ EmitTriangle(Triangle,m_SubsetIndex,0,0);continue; }
			float Umin=min(Triangle[0].u,min(Triangle[1].u,Triangle[2].u)),Umax=max(Triangle[0].u,max(Triangle[1].u,Triangle[2].u));
			float Vmin=min(Triangle[0].v,min(Triangle[1].v,Triangle[2].v)),Vmax=max(Triangle[0].v,max(Triangle[1].v,Triangle[2].v));
			float Bounds[4];
			bool WideQuad=X1-X0>(m_aScreen[2]-m_aScreen[0])*2 || Y1-Y0>(m_aScreen[3]-m_aScreen[1])*2;
			if(!m_PerfReference && Tex.m_NumParts>=8 && WideQuad && TextureVisibleUVBounds(Triangle,m_aScreen,Tex.m_Width,Tex.m_Height,Bounds))
			{
				Umin=max(Umin,Bounds[0]);Vmin=max(Vmin,Bounds[1]);Umax=min(Umax,Bounds[2]);Vmax=min(Vmax,Bounds[3]);
				if(Umin>Umax || Vmin>Vmax) continue;
			}
			int FirstU=m_WrapU==WRAP_REPEAT?(int)floorf(Umin):0,LastU=m_WrapU==WRAP_REPEAT?(int)ceilf(Umax)-1:0;
			int FirstV=m_WrapV==WRAP_REPEAT?(int)floorf(Vmin):0,LastV=m_WrapV==WRAP_REPEAT?(int)ceilf(Vmax)-1:0;
			LastU=max(FirstU,LastU);LastV=max(FirstV,LastV);
			Info.m_Umin=Umin;Info.m_Umax=Umax;Info.m_Vmin=Vmin;Info.m_Vmax=Vmax;
			Info.m_FirstU=FirstU;Info.m_LastU=LastU;Info.m_FirstV=FirstV;Info.m_LastV=LastV;Info.m_Valid=true;
		}
		auto EmitPart=[&](const CTriangle &Info,int Part,int ru,int rv)
		{
			if(!Info.m_Valid) return;
			CTexturePart &Tile=Tex.m_pParts[Part];
			if(InvisiblePage(Tile)) { s_Counters.m_EmptySkips++;return; }
			float u0=ru+(float)Tile.m_X/Tex.m_Width,u1=ru+(float)(Tile.m_X+Tile.m_Width)/Tex.m_Width;
			float v0=rv+(float)Tile.m_Y/Tex.m_Height,v1=rv+(float)(Tile.m_Y+Tile.m_Height)/Tex.m_Height;
			if(m_WrapU==WRAP_CLAMP) { if(Tile.m_X==0) u0=-1e20f; if(Tile.m_X+Tile.m_Width==Tex.m_Width) u1=1e20f; }
			if(m_WrapV==WRAP_CLAMP) { if(Tile.m_Y==0) v0=-1e20f; if(Tile.m_Y+Tile.m_Height==Tex.m_Height) v1=1e20f; }
			// Same float bounds and clipper for reference/grouped traversal.
			if(!m_PerfReference && (Info.m_Umax<u0 || Info.m_Umin>u1 || Info.m_Vmax<v0 || Info.m_Vmin>v1)) return;
			s_Counters.m_ClippedTriangles++;
			if(m_pTextureProfile) m_pTextureProfile[&Tex-m_aTextures].m_ClippedCandidates++;
			CClipVertex Polygon[12];int Count=ClipTextureTriangle(Info.m_aVertices,u0,v0,u1,v1,Polygon);
			for(int k=1;k+1<Count;k++) { CClipVertex Out[]={Polygon[0],Polygon[k],Polygon[k+1]};EmitTriangle(Out,Part,ru,rv); }
		};
		if(!m_PerfReference && !m_QuadPageReference && !Tex.m_ArrayTiles && TextureQuadCanGroupPages(pX,pY,m_aU,m_aV,pCorner))
		{
			// Same clipped triangles/attributes, one convex quad only. Disjoint
			// fragments can share each physical page without returning to it for
			// triangle two or another repeat. Never cross a quad/layer boundary.
			if(m_pTextureProfile) m_pTextureProfile[&Tex-m_aTextures].m_GroupedQuads++;
			for(int Part=0;Part<Tex.m_NumParts;Part++) for(const auto &Info:aTriangles)
				if(Info.m_Valid) for(int ru=Info.m_FirstU;ru<=Info.m_LastU;ru++) for(int rv=Info.m_FirstV;rv<=Info.m_LastV;rv++)
					EmitPart(Info,Part,ru,rv);
		}
		else for(const auto &Info:aTriangles)
		{
			if(Info.m_Valid) for(int ru=Info.m_FirstU;ru<=Info.m_LastU;ru++) for(int rv=Info.m_FirstV;rv<=Info.m_LastV;rv++)
				for(int Part=0;Part<Tex.m_NumParts;Part++) EmitPart(Info,Part,ru,rv);
		}
	}
	void UploadPart(CTexturePart &Part,int X,int Y,int Width,int Height,int Format,const u8 *pIn,int Stride)
	{
		m_TextureBinding.Invalidate();
		int Bpp = Format == CImageInfo::FORMAT_RGB ? 3 : Format == CImageInfo::FORMAT_ALPHA ? 1 : 4;
		u8 *pOut = (u8 *)Part.m_Tex.data;
		for(int y = 0; y < Height; y++)
		{
			if((y&31)==0) NativeNetworkPoll();
			for(int x = 0; x < Width; x++)
			{
			size_t Offset = MortonOffset(X+x, Y+y, Part.m_Tex.width);
			const u8 *pPixel = pIn + ((size_t)y*Stride+x)*Bpp;
			if(Format == CImageInfo::FORMAT_ALPHA) pOut[Offset] = pPixel[0];
			else
			{
				if(Part.m_Tex.fmt==GPU_RGB8)
				{
					u8 *pDst=pOut+Offset*3;pDst[0]=pPixel[2];pDst[1]=pPixel[1];pDst[2]=pPixel[0];
				}
				else
				{
					u8 *pDst = pOut+Offset*4;
					u8 Alpha=Bpp==4?pPixel[3]:255;
					float a=Alpha/255.f;
					pDst[0] = Alpha;
					pDst[1] = (u8)(pPixel[2]*a);pDst[2] = (u8)(pPixel[1]*a);pDst[3] = (u8)(pPixel[0]*a);
				}
			}
			}
		}
		C3D_TexFlush(&Part.m_Tex);
	}
	void Upload(CTexture &Tex,int X,int Y,int Width,int Height,int Format,const void *pData)
	{
		int Bpp=Format==CImageInfo::FORMAT_RGB?3:Format==CImageInfo::FORMAT_ALPHA?1:4;
		for(int i=0;i<Tex.m_NumParts;i++)
		{
			CTexturePart &Part=Tex.m_pParts[i];
			if(!Part.m_Resident) continue;
			int x0=max(X,Part.m_X),y0=max(Y,Part.m_Y),x1=min(X+Width,Part.m_X+Part.m_Width),y1=min(Y+Height,Part.m_Y+Part.m_Height);
			if(x1<=x0 || y1<=y0) continue;
			const u8 *pIn=(const u8 *)pData+((y0-Y)*Width+x0-X)*Bpp;
			UploadPart(Part,x0-Part.m_X,y0-Part.m_Y,x1-x0,y1-y0,Format,pIn,Width);
		}
	}
	void DiscardTexture(int Slot)
	{
		ResourceBarrier();
		CTexture &Tex=m_aTextures[Slot];
		ReleaseResident(Tex);
		for(int i=0;i<Tex.m_NumParts;i++) free(Tex.m_pParts[i].m_pBacking);
		free(Tex.m_pParts);free(Tex.m_pBacking);mem_zero(&Tex,sizeof(Tex));
		if(m_Texture==Slot) { m_Texture=-1;m_Part=0; }
	}
	int InitTexture(int W,int H,int Format,int Flags)
	{
		if(W<=0 || H<=0 || W>4096 || H>4096) return -1;
		int Slot=0;
		while(Slot<MAX_TEXTURES && m_aTextures[Slot].m_Used) Slot++;
		if(Slot==MAX_TEXTURES)
		{
			ResourceBarrier();CollectTextures();
			Slot=0;while(Slot<MAX_TEXTURES && m_aTextures[Slot].m_Used) Slot++;
		}
		if(Slot==MAX_TEXTURES) return -1;
		CTexture &Tex=m_aTextures[Slot];
		Tex.m_ArrayTiles=(Flags&TEXLOAD_ARRAY_256) && W%16==0 && H%16==0;
		Tex.m_PageSize=m_CacheReference?512:TEXTURE_PAGE;
		int Cols=Tex.m_ArrayTiles?16:(W+Tex.m_PageSize-1)/Tex.m_PageSize;
		int Rows=Tex.m_ArrayTiles?16:(H+Tex.m_PageSize-1)/Tex.m_PageSize;
		int PageW=Tex.m_ArrayTiles?W/16:Tex.m_PageSize,PageH=Tex.m_ArrayTiles?H/16:Tex.m_PageSize;
		Tex.m_NumParts=Cols*Rows;
		Tex.m_pParts=(CTexturePart *)calloc(Tex.m_NumParts,sizeof(CTexturePart));
		if(!Tex.m_pParts) { mem_zero(&Tex,sizeof(Tex));return -1; }
		for(int i=0;i<Tex.m_NumParts;i++)
		{
			CTexturePart &Part=Tex.m_pParts[i];
			Part.m_X=(i%Cols)*PageW;Part.m_Y=(i/Cols)*PageH;
			Part.m_Width=min(PageW,W-Part.m_X);Part.m_Height=min(PageH,H-Part.m_Y);
			Part.m_InvWidth=1.f/NextPower(Part.m_Width);Part.m_InvHeight=1.f/NextPower(Part.m_Height);
			Part.m_Alpha.Unknown();
		}
		Tex.m_Width=W;Tex.m_Height=H;Tex.m_Format=Format;Tex.m_Used=true;
		Tex.m_PartBacking=Tex.m_ArrayTiles;
		return Slot;
	}
	static bool ReadImageRow(void *pUser,int W,int H,int Channels,int Row,const unsigned char *pPixels)
	{
		CImageInfo *pImage=(CImageInfo *)pUser;
		if(Row<0)
		{
			pImage->m_Width=W;pImage->m_Height=H;
			pImage->m_Format=Channels==3?CImageInfo::FORMAT_RGB:CImageInfo::FORMAT_RGBA;
			pImage->m_pData=mem_alloc((size_t)W*H*Channels,4);
			return pImage->m_pData!=NULL;
		}
		mem_copy((u8 *)pImage->m_pData+(size_t)Row*W*Channels,pPixels,W*Channels);return true;
	}
	static bool ReadTextureRow(void *pUser,int W,int H,int Channels,int Row,const unsigned char *pPixels)
	{
		CTextureRead &Read=*(CTextureRead *)pUser;
		if(Row<0)
		{
			Read.m_Slot=Read.m_pGraphics->InitTexture(W,H,Channels==3?CImageInfo::FORMAT_RGB:CImageInfo::FORMAT_RGBA,Read.m_Flags);
			if(Read.m_Slot<0) return false;
			CTexture &Tex=Read.m_pGraphics->m_aTextures[Read.m_Slot];
			Tex.m_PartBacking=true;Tex.m_Compressed=true;
			for(int i=0;i<Tex.m_NumParts;i++) Tex.m_pParts[i].m_Alpha.Begin(Channels);
			Read.m_Cols=Tex.m_ArrayTiles?16:(W+Tex.m_PageSize-1)/Tex.m_PageSize;
			return true;
		}
		CTexture &Tex=Read.m_pGraphics->m_aTextures[Read.m_Slot];
		int PartRow=Row/Tex.m_pParts[0].m_Height;
		for(int Col=0;Col<Read.m_Cols;Col++)
		{
			CTexturePart &Part=Tex.m_pParts[PartRow*Read.m_Cols+Col];
			CTwTextureEncoder &Encoder=Read.m_aEncoders[Col];
			Part.m_Alpha.AddRow(pPixels+Part.m_X*Channels,Part.m_Width,Channels);
			if(Row==Part.m_Y && !TwTextureEncoderOpen(&Encoder,(size_t)Part.m_Width*Part.m_Height*Channels)) return false;
			bool Last=Row==Part.m_Y+Part.m_Height-1;
			if(!TwTextureEncoderWrite(&Encoder,pPixels+Part.m_X*Channels,Part.m_Width*Channels,Last)) return false;
			if(Last) Part.m_pBacking=TwTextureEncoderTake(&Encoder,&Part.m_BackingSize);
		}
		return true;
	}
	static bool ReadMapBytes(void *pUser,const unsigned char *pBytes,unsigned Size)
	{
		CMapRead &Read=*(CMapRead *)pUser;
		while(Size)
		{
			unsigned Count=min(Size,Read.m_RowBytes-Read.m_Filled);
			mem_copy(Read.m_pRow+Read.m_Filled,pBytes,Count);Read.m_Filled+=Count;pBytes+=Count;Size-=Count;
			if(Read.m_Filled==Read.m_RowBytes)
			{
				if(Read.m_Row>=Read.m_Height || !ReadTextureRow(&Read.m_Read,Read.m_Width,Read.m_Height,Read.m_Channels,Read.m_Row++,Read.m_pRow)) return false;
				Read.m_Filled=0;
			}
		}
		return true;
	}

public:
	bool PerfReference() const { return m_PerfReference; }
	void CacheRecycleDiagnostics()
	{
		FILE *p=fopen("user/cache-recycle-results.txt","w");if(!p) return;
		int OldBudget=m_TextureBudget;m_TextureBudget=512*1024+16*1024;
		u8 *pRaw=(u8 *)malloc(512*256*4);CTextureHandle aHandles[3];bool Good=pRaw && m_Memory<=m_TextureBudget;
		auto Fill=[&](int Index) { for(int n=0;n<512*256;n++) { u8 *q=pRaw+n*4;q[0]=32+Index*64;q[1]=64;q[2]=192;q[3]=128; } };
		for(int i=0;Good && i<3;i++) { Fill(i);aHandles[i]=LoadTextureRaw(512,256,CImageInfo::FORMAT_RGBA,pRaw,CImageInfo::FORMAT_RGBA,0);Good=aHandles[i].IsValid(); }
		CNativeRenderCounters Before=s_Counters;
		for(int Pass=0;Good && Pass<9;Pass++)
		{
			Clear(0,0,0);Fill(Pass%3);Good=VerifyRawTexture(aHandles[Pass%3].Id(),pRaw);
			for(int Frame=0;Good && Frame<3;Frame++)
			{
				Clear(0,0,0);MapScreen(0,0,400,240);TextureSet(aHandles[Pass%3]);BlendNormal();QuadsBegin();SetColor(1,1,1,1);
				CQuadItem Quad(0,0,400,240);QuadsDrawTL(&Quad,1);QuadsEnd();Swap();
			}
			gspWaitForVBlank();u16 Width,Height;u8 *pFrame=gfxGetFramebuffer(GFX_TOP,GFX_LEFT,&Width,&Height);GSPGPU_InvalidateDataCache(pFrame,Width*Height*3);
			const u8 *q=pFrame+(200*240+119)*3;int R=(u8)((32+(Pass%3)*64)*(128/255.f));
			Good=Good && abs((int)q[2]-R)<=2 && abs((int)q[1]-32)<=2 && abs((int)q[0]-96)<=2;
			Good=Good && m_Memory<=m_TextureBudget;
		}
		Good=Good && s_Counters.m_Reuses-Before.m_Reuses>=10 && s_Counters.m_AllocRetries==Before.m_AllocRetries;
		WaitForIdle();for(auto &Handle:aHandles) if(Handle.IsValid()) DiscardTexture(Handle.Id());free(pRaw);m_TextureBudget=OldBudget;
		fprintf(p,"%s exact-slot-reuse reuse=%llu alloc-retries=%llu\nDONE failures=%d\n",Good?"PASS":"FAIL",s_Counters.m_Reuses-Before.m_Reuses,s_Counters.m_AllocRetries-Before.m_AllocRetries,Good?0:1);fclose(p);
	}
	void CollectMapTextures()
	{
		Flush();DrainCommands();if(m_InFrame) { EndSubmission();m_InFrame=false; }m_Recording=false;
		CompletePendingPresent();
		C3D_FrameBegin(C3D_FRAME_SYNCDRAW);CollectTextures();EndSubmission();NativeNetworkPoll();
	}
	CTextureHandle LoadMapTexture(IMap *pMap,int Data,int W,int H,int Format,int Flags)
	{
		if(!pMap || W<=0 || H<=0 || W>4096 || H>4096 || (Format!=CImageInfo::FORMAT_RGB && Format!=CImageInfo::FORMAT_RGBA))
		{ TextureFailure("invalid embedded image metadata","map image");return CTextureHandle(); }
		Flush();CMapRead Read={};Read.m_Read.m_pGraphics=this;Read.m_Read.m_Slot=-1;Read.m_Read.m_Flags=Flags;
		Read.m_Width=W;Read.m_Height=H;Read.m_Channels=Format==CImageInfo::FORMAT_RGB?3:4;Read.m_RowBytes=W*Read.m_Channels;
		Read.m_pRow=(u8 *)malloc(Read.m_RowBytes);
		bool Good=Read.m_pRow && ReadTextureRow(&Read.m_Read,W,H,Read.m_Channels,-1,0) &&
			pMap->NativeStreamData(Data,Read.m_RowBytes*H,ReadMapBytes,&Read) && Read.m_Row==H && Read.m_Filled==0;
		for(int i=0;i<16;i++) TwTextureEncoderClose(&Read.m_Read.m_aEncoders[i]);
		free(Read.m_pRow);
		if(!Good)
		{
			if(Read.m_Read.m_Slot>=0) DiscardTexture(Read.m_Read.m_Slot);
			dbg_msg("3ds/texture","FAILED embedded map image block=%d %dx%d (stream/size/RAM)",Data,W,H);return CTextureHandle();
		}
		dbg_msg("3ds/texture","embedded stream block=%d %dx%d rows=%d (no full decoded block)",Data,W,H,Read.m_Row);
		return CreateTextureHandle(Read.m_Read.m_Slot);
	}
	uLong TextureSignature(int Slot,bool &Good)
	{
		CTexture &Tex=m_aTextures[Slot];
		uLong Crc=crc32(0,NULL,0);Good=false;
		int Channels=Tex.m_Format==CImageInfo::FORMAT_RGB?3:4;
		for(int i=0;i<Tex.m_NumParts;i++)
		{
			CTexturePart &Part=Tex.m_pParts[i];
			uLongf Bytes=(uLongf)Part.m_Width*Part.m_Height*Channels,Actual=Bytes;
			u8 *pRaw=(u8 *)malloc(Bytes);if(!pRaw) return 0;
			bool Decoded=uncompress(pRaw,&Actual,Part.m_pBacking,Part.m_BackingSize)==Z_OK && Actual==Bytes;
			if(Decoded) Crc=crc32(Crc,pRaw,Bytes);
			free(pRaw);if(!Decoded) return 0;
		}
		Good=true;return Crc;
	}
	bool CompareOriginalPng(const char *pName,int Flags,uLong &Signature)
	{
		ResourceBarrier();
		auto Handle=LoadTexture(pName,IStorage::TYPE_ALL,CImageInfo::FORMAT_AUTO,Flags);
		if(!Handle.IsValid()) return false;
		BeginFrame();DrainCommands();BeginGpuFrame();
		char aPath[IO_MAX_PATH_LENGTH];
		IOHANDLE File=m_pStorage->OpenFile(pName,IOFLAG_READ,IStorage::TYPE_ALL,aPath,sizeof(aPath));
		if(File) io_close(File);
		png_t Png={};png_init(NULL,NULL);
		int Error=File?png_open_file(&Png,aPath):PNG_FILE_ERROR;
		if(Error!=PNG_NO_ERROR) { if(File && Error!=PNG_FILE_ERROR) png_close_file(&Png);DiscardTexture(Handle.Id());return false; }
		uLong Bytes=(uLong)Png.width*Png.height*Png.bpp;
		u8 *pPixels=(u8 *)malloc(Bytes);
		bool Good=pPixels && png_get_data(&Png,pPixels)==PNG_NO_ERROR;
		CTexture &Tex=m_aTextures[Handle.Id()];
		Good=Good && (int)Png.width==Tex.m_Width && (int)Png.height==Tex.m_Height &&
			Png.bpp==(Tex.m_Format==CImageInfo::FORMAT_RGB?3:4);
		Signature=crc32(0,NULL,0);
		if(Good) for(int i=0;i<Tex.m_NumParts;i++)
		{
			CTexturePart &Part=Tex.m_pParts[i];
			uLongf RawBytes=(uLongf)Part.m_Width*Part.m_Height*Png.bpp,Actual=RawBytes;
			u8 *pPart=(u8 *)malloc(RawBytes);
			Good=pPart && uncompress(pPart,&Actual,Part.m_pBacking,Part.m_BackingSize)==Z_OK && Actual==RawBytes;
			if(Good) for(int y=0;y<Part.m_Height;y++)
			{
				const u8 *pRow=pPixels+((size_t)(Part.m_Y+y)*Tex.m_Width+Part.m_X)*Png.bpp;
				if(memcmp(pPart+(size_t)y*Part.m_Width*Png.bpp,pRow,Part.m_Width*Png.bpp)) Good=false;
				Signature=crc32(Signature,pRow,Part.m_Width*Png.bpp);
			}
			if(Good) Good=EnsureResident(Tex,i);
			// Validate the actual swizzled GPU bytes, including implicit RGB8
			// alpha=255. This catches format/channel mistakes independently of
			// the compressed CPU backing's pixel equality check above.
			if(Good) for(int y=0;y<Part.m_Height && Good;y++) for(int x=0;x<Part.m_Width;x++)
			{
				const u8 *pSource=pPart+((size_t)y*Part.m_Width+x)*Png.bpp;
				size_t Offset=MortonOffset(x,y,Part.m_Tex.width);
				bool Rgb=Part.m_Tex.fmt==GPU_RGB8;
				const u8 *pGpu=(const u8 *)Part.m_Tex.data+Offset*(Rgb?3:4);
				u8 A=Png.bpp==4?pSource[3]:255;
				if(Rgb) Good=pGpu[0]==pSource[2] && pGpu[1]==pSource[1] && pGpu[2]==pSource[0] && A==255;
				else Good=pGpu[0]==A && pGpu[1]==(u8)(pSource[2]*(A/255.f)) && pGpu[2]==(u8)(pSource[1]*(A/255.f)) && pGpu[3]==(u8)(pSource[0]*(A/255.f));
				if(!Good) break;
			}
			free(pPart);if(!Good) break;
		}
		png_close_file(&Png);free(pPixels);
		bool Decoded=false;uLong Stored=Good?TextureSignature(Handle.Id(),Decoded):0;
		DiscardTexture(Handle.Id());return Good && Decoded && Stored==Signature;
	}
	bool VerifyRawTexture(int Slot,const u8 *pPixels,int Channels=4)
	{
		ResourceBarrier();
		BeginFrame();DrainCommands();BeginGpuFrame();
		CTexture &Tex=m_aTextures[Slot];
		for(int i=0;i<Tex.m_NumParts;i++)
		{
			CTexturePart &Part=Tex.m_pParts[i];uLongf Bytes=(uLongf)Part.m_Width*Part.m_Height*Channels,Actual=Bytes;
			u8 *pDecoded=(u8 *)malloc(Bytes);if(!pDecoded) return false;
			bool Good=uncompress(pDecoded,&Actual,Part.m_pBacking,Part.m_BackingSize)==Z_OK && Actual==Bytes;
			for(int y=0;y<Part.m_Height && Good;y++)
				Good=memcmp(pDecoded+(size_t)y*Part.m_Width*Channels,pPixels+((size_t)(Part.m_Y+y)*Tex.m_Width+Part.m_X)*Channels,Part.m_Width*Channels)==0;
			if(Good) Good=EnsureResident(Tex,i);
			for(int y=0;y<Part.m_Height && Good;y++) for(int x=0;x<Part.m_Width;x++)
			{
				const u8 *pSource=pDecoded+((size_t)y*Part.m_Width+x)*Channels;
				u8 Alpha=Channels==4?pSource[3]:255;
				bool Rgb=Part.m_Tex.fmt==GPU_RGB8;size_t Offset=MortonOffset(x,y,Part.m_Tex.width);
				const u8 *pGpu=(const u8 *)Part.m_Tex.data+Offset*(Rgb?3:4);
				if(Rgb) Good=pGpu[0]==pSource[2] && pGpu[1]==pSource[1] && pGpu[2]==pSource[0] && Alpha==255;
				else Good=pGpu[0]==Alpha && pGpu[1]==(u8)(pSource[2]*(Alpha/255.f)) && pGpu[2]==(u8)(pSource[1]*(Alpha/255.f)) && pGpu[3]==(u8)(pSource[0]*(Alpha/255.f));
				if(!Good) break;
			}
			free(pDecoded);if(!Good) return false;
		}
		return true;
	}
	bool RawBackgroundDiagnostics()
	{
		u8 *pPixels=(u8 *)malloc(1024*1024*4);if(!pPixels) return false;
		for(int y=0;y<1024;y++) for(int x=0;x<1024;x++)
		{
			u8 *p=pPixels+(y*1024+x)*4;p[0]=(x/16)%256;p[1]=(y/16)%256;p[2]=128;p[3]=255;
		}
		void *apPressure[512];int Count=0;
		while(Count<512 && (apPressure[Count]=malloc(256*1024))) Count++;
		int Exhausted=Count,Release=min(Count,8);while(Release--) free(apPressure[--Count]);
		void *pLarge=malloc(4*1024*1024);bool Bounded=!pLarge;free(pLarge);
		auto Handle=LoadTextureRaw(1024,1024,CImageInfo::FORMAT_RGBA,pPixels,CImageInfo::FORMAT_RGBA,0);
		bool Good=Exhausted<512 && Bounded && Handle.IsValid();
		if(Good) Good=VerifyRawTexture(Handle.Id(),pPixels);
		u8 aUpdate[2*2*4];for(int i=0;i<4;i++) { aUpdate[i*4]=255;aUpdate[i*4+1]=0;aUpdate[i*4+2]=32;aUpdate[i*4+3]=128; }
		if(Good) Good=LoadTextureRawSub(Handle,255,64,2,2,CImageInfo::FORMAT_RGBA,aUpdate)==0;
		for(int y=0;y<2;y++) mem_copy(pPixels+((64+y)*1024+255)*4,aUpdate+y*8,8);
		if(Good) Good=VerifyRawTexture(Handle.Id(),pPixels);
		if(Handle.IsValid()) DiscardTexture(Handle.Id());
		while(Count) { free(apPressure[--Count]); } free(pPixels);return Good;
	}
	bool StreamTextureDiagnostics(const char *pPath,int Flags,bool Reject)
	{
		IEngineMap *pMap=CreateEngineMap();bool Good=pMap->Load(pPath,m_pStorage);
		if(!Good) { delete pMap;return false; }
		int Start,Num;pMap->GetType(MAPITEMTYPE_IMAGE,&Start,&Num);
		if(Num!=1) { delete pMap;return false; }
		const CMapItemImage Image=*(const CMapItemImage *)pMap->GetItem(Start,0,0);
		int Channels=Image.m_Version==1?4:3;size_t Bytes=(size_t)Image.m_Width*Image.m_Height*Channels;
		u8 *pExpected=Reject?0:(u8 *)malloc(Bytes);
		if(!Reject && !pExpected) { delete pMap;return false; }
		if(pExpected) for(int y=0;y<Image.m_Height;y++) for(int x=0;x<Image.m_Width;x++)
		{
			u8 *p=pExpected+((size_t)y*Image.m_Width+x)*Channels;p[0]=(x/16)%256;p[1]=(y/16)%256;p[2]=128;if(Channels==4) p[3]=255;
		}
		void *apPressure[512];int Count=0;
		if(!Reject)
		{
			while(Count<512 && (apPressure[Count]=malloc(256*1024))) Count++;
			int Release=min(Count,4);while(Release--) free(apPressure[--Count]);
			Good=!pMap->GetData(Image.m_ImageData); // The old full decoded block must genuinely fail here.
			pMap->UnloadData(Image.m_ImageData);
		}
		int Before=0;for(const CTexture &Tex:m_aTextures) Before+=Tex.m_Used;
		auto Handle=LoadMapTexture(pMap,Image.m_ImageData,Image.m_Width,Image.m_Height,Channels==4?CImageInfo::FORMAT_RGBA:CImageInfo::FORMAT_RGB,Flags);
		if(Reject)
		{
			int After=0;for(const CTexture &Tex:m_aTextures) After+=Tex.m_Used;
			Good=!Handle.IsValid() && Before==After;
		}
		else Good=Good && Handle.IsValid() && VerifyRawTexture(Handle.Id(),pExpected,Channels);
		if(Handle.IsValid()) DiscardTexture(Handle.Id());
		while(Count) { free(apPressure[--Count]); }
		free(pExpected);pMap->Unload();delete pMap;return Good;
	}
	bool RunTextureDiagnostics()
	{
		FILE *pFlag=fopen("texture-test","rb");if(!pFlag) return false;fclose(pFlag);
		FILE *pReport=fopen("user/texture-validation-results.txt","w");if(!pReport) return true;
		struct CCase { const char *m_pName;int m_Flags; };
		const CCase aCases[]={
			{"game.png",0},{"mapres/bg_cloud1.png",0},{"mapres/bg_cloud2.png",0},
			{"mapres/bg_cloud3.png",0},{"mapres/grass_doodads.png",TEXLOAD_ARRAY_256},
			{"mapres/grass_main.png",TEXLOAD_ARRAY_256},{"mapres/mountains.png",0},{"mapres/sun.png",0},
			{"texture-tests/rgb-filters.png",0},{"texture-tests/rgba-filters.png",0},
			{"texture-tests/partial-pages.png",0},
			{"texture-tests/opacity-pages.png",0},
		};
		int Failures=0;uLong GrassSignature=0;
		for(const CCase &Case:aCases)
		{
			fprintf(pReport,"BEGIN %s\n",Case.m_pName);fflush(pReport);
			uLong Signature=0;bool Good=CompareOriginalPng(Case.m_pName,Case.m_Flags,Signature);
			fprintf(pReport,"%s original-pixels %s crc=%08lx\n",Good?"PASS":"FAIL",Case.m_pName,Signature);fflush(pReport);
			if(!Good) Failures++;
			if(strcmp(Case.m_pName,"mapres/grass_main.png")==0) GrassSignature=Signature;
		}
		const char *aBad[]={"texture-tests/bad-crc.png","texture-tests/truncated.png","texture-tests/missing.png"};
		for(const char *pBad:aBad)
		{
			int Before=0;for(const CTexture &Tex:m_aTextures) Before+=Tex.m_Used;
			auto Handle=LoadTexture(pBad,IStorage::TYPE_ALL,CImageInfo::FORMAT_AUTO,0);
			int After=0;for(const CTexture &Tex:m_aTextures) After+=Tex.m_Used;
			bool Good=!Handle.IsValid() && Before==After;
			fprintf(pReport,"%s clean-rejection %s\n",Good?"PASS":"FAIL",pBad);fflush(pReport);
			if(!Good) Failures++;
			if(Handle.IsValid()) DiscardTexture(Handle.Id());
		}
		// Exhaust normal malloc RAM, then release only 2 MiB. A full RGBA atlas
		// cannot be allocated, but lossless row/page streaming must still work.
		void *apPressure[512];int Count=0;
		while(Count<512 && (apPressure[Count]=malloc(256*1024))) Count++;
		int Exhausted=Count;int Release=min(Count,8);
		while(Release--) free(apPressure[--Count]);
		void *pFullImage=malloc(4*1024*1024);bool FullImageFails=!pFullImage;free(pFullImage);
		auto Handle=LoadTexture("mapres/grass_main.png",IStorage::TYPE_ALL,CImageInfo::FORMAT_AUTO,TEXLOAD_ARRAY_256);
		bool Decoded=false;uLong Signature=Handle.IsValid()?TextureSignature(Handle.Id(),Decoded):0;
		bool Good=Exhausted<512 && FullImageFails && Handle.IsValid() && Decoded && Signature==GrassSignature;
		fprintf(pReport,"%s low-memory-atlas full-image-allocation-failed=%d crc=%08lx\n",Good?"PASS":"FAIL",FullImageFails,Signature);
		if(Handle.IsValid()) DiscardTexture(Handle.Id());
		while(Count) free(apPressure[--Count]);
		if(!Good) Failures++;
		bool RawGood=RawBackgroundDiagnostics();
		fprintf(pReport,"%s bounded-raw-background-and-cross-page-RGBA-update\n",RawGood?"PASS":"FAIL");if(!RawGood) Failures++;
		const char *apStream[]={"texture-tests/raw-stream-good.map","texture-tests/raw-stream-good.map","texture-tests/raw-stream-rgb.map",
			"texture-tests/raw-stream-corrupt.map","texture-tests/raw-stream-short.map","texture-tests/raw-stream-long.map"};
		for(int n=0;n<6;n++)
		{
			bool StreamGood=StreamTextureDiagnostics(apStream[n],n==1?TEXLOAD_ARRAY_256:0,n>=3);
			fprintf(pReport,"%s embedded-stream case=%d full-image-denied=%d reject=%d\n",StreamGood?"PASS":"FAIL",n,n<3,n>=3);fflush(pReport);
			if(!StreamGood) Failures++;
		}
		fprintf(pReport,"DONE failures=%d\n",Failures);fclose(pReport);
		NativeStatus(Failures?"Texture validation FAILED":"Texture validation PASSED");return true;
	}
	void DumpAlphaDiagnostics()
	{
		for(int i=0;i<MAX_TEXTURES;i++)
			if(m_aTextures[i].m_Used && m_aTextures[i].m_Format==CImageInfo::FORMAT_ALPHA && m_aTextures[i].m_pBacking)
			{
				char aName[96];snprintf(aName,sizeof(aName),"user/render-mask-%d.pgm",i);
				FILE *pFile=fopen(aName,"wb");if(!pFile) continue;
				fprintf(pFile,"P5\n%d %d\n255\n",m_aTextures[i].m_Width,m_aTextures[i].m_Height);
				fwrite(m_aTextures[i].m_pBacking,1,m_aTextures[i].m_Width*m_aTextures[i].m_Height,pFile);fclose(pFile);
			}
	}
	CGraphics3DS() : m_pStorage(NULL), m_pTarget(NULL), m_pShader(NULL), m_pVertices(NULL),
		m_NumVertices(0), m_BatchStart(0), m_Texture(-1), m_WhiteTexture(-1), m_Part(0), m_Blend(1),
		m_WrapU(WRAP_REPEAT), m_WrapV(WRAP_REPEAT), m_Drawing(0), m_Memory(0),
		m_Initialized(false), m_InFrame(false), m_Clip(false), m_Rotation(0)
	{
		mem_zero(m_aTextures, sizeof(m_aTextures));
		m_ScreenWidth = m_DesktopScreenWidth = 400;
		m_ScreenHeight = m_DesktopScreenHeight = 240;
		m_aScreen[0] = m_aScreen[1] = 0; m_aScreen[2] = 400; m_aScreen[3] = 240;
	}
	int Init() override
	{
		m_pStorage = Kernel()->RequestInterface<IStorage>();
		FILE *pReference=fopen("cache-reference","rb");
		m_CacheReference=pReference!=NULL;if(pReference) fclose(pReference);
		if(m_CacheReference) dbg_msg("3ds/cache","developer reference: 512px RGBA8, no invisible-page culling");
		FILE *pPerf=fopen("perf-reference","rb");m_PerfReference=pPerf!=NULL;if(pPerf) fclose(pPerf);
		FILE *pBind=fopen("texture-bind-reference","rb");m_BindReference=pBind!=NULL;if(pBind) fclose(pBind);
		FILE *pQuadPage=fopen("quad-page-reference","rb");m_QuadPageReference=pQuadPage!=NULL;if(pQuadPage) fclose(pQuadPage);
		FILE *pPipeline=fopen("pipeline-reference","rb");m_Deferred=pPipeline==NULL;if(pPipeline) fclose(pPipeline);
		FILE *pSchedule=fopen("schedule-reference","rb");m_ScheduleReference=pSchedule!=NULL;if(pSchedule) fclose(pSchedule);
		m_pCommands=(CNativeDrawCommand *)malloc(COMMAND_CAPACITY*sizeof(CNativeDrawCommand));
		if(!m_pCommands) { m_Deferred=false;dbg_msg("3ds/pipeline","command allocation failed; synchronous fallback"); }
		m_VertexCapacity=m_Deferred?(int)CNativeFrameArena::HALF_VERTICES:(int)MAX_VERTICES;
		FILE *pAhead=fopen("render-ahead-reference","rb");
		m_RenderAhead=NativeNewCpuSpeedupRequested() && m_Deferred && !m_ScheduleReference && !pAhead;
		if(pAhead) fclose(pAhead);
		FILE *pSmall=fopen("pipeline-small-buffers","rb");
		if(pSmall) { fclose(pSmall);m_VertexCapacity=96;m_CommandCapacity=4; }
		FILE *pProfile=fopen("render-texture-profile","rb");
		if(pProfile) { fclose(pProfile);m_pTextureProfile=(CTextureProfile *)calloc(MAX_TEXTURES,sizeof(CTextureProfile)); }
		if(m_PerfReference) dbg_msg("3ds/perf","developer reference: ordered tiles, uncached pipeline setup, unculled UV candidates");
		if(!C3D_Init(2*C3D_DEFAULT_CMDBUF_SIZE)) { free(m_pCommands);m_pCommands=nullptr;return -1; }
		m_pTarget = C3D_RenderTargetCreate(240, 400, GPU_RB_RGBA8, -1);
		m_pVertexAllocation=(CVertex *)linearAlloc(MAX_VERTICES*sizeof(CVertex));m_pVertices=m_pVertexAllocation;
		m_pShader = DVLB_ParseFile((u32 *)vertex_shbin, vertex_shbin_size);
		if(!m_pTarget || !m_pVertices || !m_pShader)
		{
			if(m_pVertexAllocation) linearFree(m_pVertexAllocation);
			free(m_pCommands);m_pCommands=nullptr;
			if(m_pShader) DVLB_Free(m_pShader);
			C3D_Fini();
			return -1;
		}
		shaderProgramInit(&m_Program);
		shaderProgramSetVsh(&m_Program, &m_pShader->DVLE[0]);
		m_ProjectionUniform = shaderInstanceGetUniformLocation(m_Program.vertexShader, "projection");
		LinkOutput();
		m_Initialized = true;
		NativeCpuReport();
		NativeAssetsReport();
		dbg_msg("3ds/present","mode=%s pending-limit=1 extra-render-targets=0",m_RenderAhead?"render-ahead":"same-submit");
		dbg_msg("3ds/schedule","mode=%s gpu-fence=1 display-latch-fence=1",m_ScheduleReference?"next-vblank-reference":"pending-present");
		dbg_msg("3ds/pipeline","deferred=%d vertex-bytes=%u arena-vertices=%d queue-capacity=%d metadata-bytes=%u",
			m_Deferred,(unsigned)(MAX_VERTICES*sizeof(CVertex)),m_VertexCapacity,m_CommandCapacity,(unsigned)(COMMAND_CAPACITY*sizeof(CNativeDrawCommand)));
		u8 aWhite[8*8*4]; memset(aWhite, 255, sizeof(aWhite));
		m_WhiteTexture = LoadTextureRaw(8,8,CImageInfo::FORMAT_RGBA,aWhite,CImageInfo::FORMAT_RGBA,0).Id();
		if(m_WhiteTexture < 0) { Shutdown(); return -1; }
		CConfig *pConfig = Kernel()->RequestInterface<IConfigManager>()->Values();
		dbg_msg("3ds/cpu","fps-limit-enabled=%d configured-maxfps=%d",pConfig->m_GfxLimitFps,pConfig->m_GfxMaxFps);
		pConfig->m_GfxScreenWidth = 400; pConfig->m_GfxScreenHeight = 240;
		NativeStatus("Native PICA200 renderer initialized.");
		return 0;
	}
	void Shutdown() override
	{
		if(!m_Initialized) return;
		Flush();DrainCommands();if(m_InFrame) EndSubmission();m_InFrame=false;m_Recording=false;
		CompletePendingPresent();
		dbg_assert(m_AheadRenders==m_AheadPresents,"shutdown must present every completed render");
		dbg_msg("3ds/present","shutdown renders=%llu presents=%llu pending=%d",m_AheadRenders,m_AheadPresents,m_PresentPending);
		dbg_msg("3ds/pipeline","shutdown deferred=%d prepared-before-gpu=%llu replays=%llu command-drains=%llu vertex-drains=%llu mutation-fences=%llu",
			m_Deferred,m_DeferredVertices,m_Replays,m_CommandDrains,m_VertexDrains,m_MutationFences);
		dbg_msg("3ds/schedule","shutdown latch-ready=%llu latch-waits=%llu latch-wakeups=%llu",m_PresentSkips,m_PresentWaits,m_PresentWakeups);
		// Wait for the final frame before releasing any texture or vertex storage.
		C3D_FrameBegin(0); EndSubmission();
		C3D_FrameBegin(0); EndSubmission();
		for(int i=0;i<MAX_TEXTURES;i++) if(m_aTextures[i].m_Used) m_aTextures[i].m_Retired=true;
		CollectTextures();
		free(m_pTextureProfile);m_pTextureProfile=nullptr;
		shaderProgramFree(&m_Program); DVLB_Free(m_pShader);
		linearFree(m_pVertexAllocation);m_pVertexAllocation=m_pVertices=nullptr;
		free(m_pCommands);m_pCommands=nullptr;
		C3D_Fini(); m_Initialized = false;
	}
	void Clear(float r,float g,float b) override
	{
		BeginFrame(); Flush();
		// Framebuffer clear colors use RGBA byte order, unlike vertex colors.
		u32 C = Color(r,g,b,1);
		C = ((C&255)<<24) | ((C&0xff00)<<8) | ((C&0xff0000)>>8) | 255;
		if(m_Deferred) { CNativeDrawCommand Command={};Command.m_Clear=C;QueueCommand(Command); }
		else GpuClear(C);
	}
	void MapScreen(float x0,float y0,float x1,float y1) override
	{
		if(m_aScreen[0]==x0 && m_aScreen[1]==y0 && m_aScreen[2]==x1 && m_aScreen[3]==y1) return;
		Flush(); m_aScreen[0]=x0; m_aScreen[1]=y0; m_aScreen[2]=x1; m_aScreen[3]=y1;m_ProjectionDirty=true;
	}
	void GetScreen(float *x0,float *y0,float *x1,float *y1) override
	{ *x0=m_aScreen[0]; *y0=m_aScreen[1]; *x1=m_aScreen[2]; *y1=m_aScreen[3]; }
	void ClipEnable(int x,int y,int w,int h) override
	{
		Flush(); m_Clip=true;
		m_ClipX=clamp(x,0,400); m_ClipY=clamp(y,0,240);
		m_ClipW=clamp(x+w-m_ClipX,0,400-m_ClipX); m_ClipH=clamp(y+h-m_ClipY,0,240-m_ClipY);
	}
	void ClipDisable() override { Flush(); m_Clip=false; }
	void BlendNone() override { if(m_Blend!=0) { Flush();m_Blend=0; } }
	void BlendNormal() override { if(m_Blend!=1) { Flush();m_Blend=1; } }
	void BlendAdditive() override { if(m_Blend!=2) { Flush();m_Blend=2; } }
	void WrapNormal() override { WrapMode(WRAP_REPEAT,WRAP_REPEAT); }
	void WrapClamp() override { WrapMode(WRAP_CLAMP,WRAP_CLAMP); }
	void WrapMode(int U,int V) override { if(m_WrapU!=U || m_WrapV!=V) { Flush();m_WrapU=U;m_WrapV=V; } }
	int MemoryUsage() const override { return m_Memory; }
	int LoadPNG(CImageInfo *pImg,const char *pFilename,int StorageType) override
	{
		NativeNetworkPoll();
		mem_zero(pImg,sizeof(*pImg));
		char aPath[IO_MAX_PATH_LENGTH];
		IOHANDLE File=m_pStorage->OpenFile(pFilename,IOFLAG_READ,StorageType,aPath,sizeof(aPath));
		if(!File) { dbg_msg("3ds/png","not found: %s",pFilename); return 0; }
		if(str_startswith(pFilename,"skins/"))
		{
			// Diagnose SD recovery mixups even when the replacement is a valid
			// PNG. Do not reject custom artwork or alter the decoded pixels.
			unsigned char aChunk[4096];unsigned Size=0,Read;
			uLong Crc=crc32(0L,Z_NULL,0);
			while((Read=io_read(File,aChunk,sizeof(aChunk)))!=0)
			{
				Crc=crc32(Crc,aChunk,Read);Size+=Read;NativeNetworkPoll();
			}
			dbg_msg("3ds/skin-file","%s bytes=%u crc32=%08lx path=%s",pFilename,Size,(unsigned long)Crc,aPath);
		}
		io_close(File);
		char aError[160];
		if(!NativeReadPng(aPath,ReadImageRow,pImg,aError,sizeof(aError)))
		{
			TextureFailure(aError,pFilename);mem_free(pImg->m_pData);mem_zero(pImg,sizeof(*pImg));return 0;
		}
		return 1;
	}
	CTextureHandle LoadTextureRaw(int W,int H,int Format,const void *pData,int StoreFormat,int Flags) override
	{
		NativeNetworkPoll();
		Flush();
		if(W<=0 || H<=0 || W>4096 || H>4096 || !pData)
		{ dbg_msg("3ds/texture","unsupported texture dimensions %dx%d",W,H); return CTextureHandle(); }
		int Slot=InitTexture(W,H,Format,Flags);
		if(Slot<0) { TextureFailure("texture metadata","raw image");return CTextureHandle(); }
		CTexture &Tex=m_aTextures[Slot];
		int Bpp=Format==CImageInfo::FORMAT_ALPHA?1:Format==CImageInfo::FORMAT_RGB?3:4;
		if(Bpp!=1) for(int i=0;i<Tex.m_NumParts;i++)
		{
			CTexturePart &Part=Tex.m_pParts[i];Part.m_Alpha.Begin(Bpp);
			for(int y=0;y<Part.m_Height;y++) Part.m_Alpha.AddRow((const u8 *)pData+((size_t)(Part.m_Y+y)*W+Part.m_X)*Bpp,Part.m_Width,Bpp);
		}
		if(Tex.m_ArrayTiles || Bpp!=1)
		{
			// Embedded RGBA/RGB backgrounds need the same bounded per-page
			// backing as streamed PNGs; a second full-image compressBound buffer
			// can otherwise exhaust the Old 3DS heap after a large map loads.
			Tex.m_PartBacking=true;Tex.m_Compressed=true;
			for(int i=0;i<Tex.m_NumParts;i++)
			{
				CTexturePart &Part=Tex.m_pParts[i];
				uLong Size=(uLong)Part.m_Width*Part.m_Height*Bpp;
				u8 *pRaw=(u8 *)malloc(Size);
				Part.m_BackingSize=compressBound(Size);Part.m_pBacking=(u8 *)malloc(Part.m_BackingSize);
				if(pRaw && Part.m_pBacking)
				{
					for(int y=0;y<Part.m_Height;y++) mem_copy(pRaw+y*Part.m_Width*Bpp,(const u8 *)pData+((Part.m_Y+y)*W+Part.m_X)*Bpp,Part.m_Width*Bpp);
					int Result=compress2(Part.m_pBacking,&Part.m_BackingSize,pRaw,Size,Z_BEST_SPEED);
					free(pRaw);
					if(Result==Z_OK)
					{
						void *pSmall=realloc(Part.m_pBacking,Part.m_BackingSize);if(pSmall) Part.m_pBacking=(u8 *)pSmall;
						NativeNetworkPoll();continue;
					}
				}
				else free(pRaw);
				TextureFailure("raw page backing","embedded texture");
				for(int j=0;j<Tex.m_NumParts;j++) free(Tex.m_pParts[j].m_pBacking);
				free(Tex.m_pParts);mem_zero(&Tex,sizeof(Tex));return CTextureHandle();
			}
			return CreateTextureHandle(Slot);
		}
		uLong Size=(uLong)W*H*Bpp;
		Tex.m_Compressed=Format!=CImageInfo::FORMAT_ALPHA;
		Tex.m_BackingSize=Tex.m_Compressed?compressBound(Size):Size;
		Tex.m_pBacking=(u8 *)malloc(Tex.m_BackingSize);
		if(!Tex.m_pBacking || (Tex.m_Compressed && compress2(Tex.m_pBacking,&Tex.m_BackingSize,(const Bytef *)pData,Size,Z_BEST_SPEED)!=Z_OK))
		{
			free(Tex.m_pBacking);free(Tex.m_pParts);mem_zero(&Tex,sizeof(Tex));
			return CTextureHandle();
		}
		if(!Tex.m_Compressed) mem_copy(Tex.m_pBacking,pData,Size);
		else { void *pSmall=realloc(Tex.m_pBacking,Tex.m_BackingSize);if(pSmall) Tex.m_pBacking=(u8 *)pSmall; }
		NativeNetworkPoll();
		return CreateTextureHandle(Slot);
	}
	int LoadTextureRawSub(CTextureHandle Handle,int X,int Y,int W,int H,int Format,const void *pData) override
	{
		Flush();
		int Id=Handle.Id();
		if(Id<0 || Id>=MAX_TEXTURES || !m_aTextures[Id].m_Used || !pData) return -1;
		CTexture &Tex=m_aTextures[Id];
		if(X<0 || Y<0 || W<0 || H<0 || X+W>Tex.m_Width || Y+H>Tex.m_Height) return -1;
		int Bpp=Tex.m_Format==CImageInfo::FORMAT_ALPHA?1:Tex.m_Format==CImageInfo::FORMAT_RGB?3:4;
		if(Format!=Tex.m_Format) return -1;
		ResourceBarrier();
		for(int i=0;i<Tex.m_NumParts;i++)
		{
			CTexturePart &Part=Tex.m_pParts[i];
			if(X<Part.m_X+Part.m_Width && X+W>Part.m_X && Y<Part.m_Y+Part.m_Height && Y+H>Part.m_Y)
				InvalidateAlpha(Tex,Part);
		}
		if(Tex.m_PartBacking)
		{
			for(int i=0;i<Tex.m_NumParts;i++)
			{
				CTexturePart &Part=Tex.m_pParts[i];
				int x0=max(X,Part.m_X),x1=min(X+W,Part.m_X+Part.m_Width),y0=max(Y,Part.m_Y),y1=min(Y+H,Part.m_Y+Part.m_Height);
				if(x1<=x0 || y1<=y0) continue;
				uLongf Size=(uLongf)Part.m_Width*Part.m_Height*Bpp;
				u8 *pRaw=(u8 *)malloc(Size);
				if(!pRaw || uncompress(pRaw,&Size,Part.m_pBacking,Part.m_BackingSize)!=Z_OK) { free(pRaw);return -1; }
				for(int y=y0;y<y1;y++) mem_copy(pRaw+((y-Part.m_Y)*Part.m_Width+x0-Part.m_X)*Bpp,(const u8 *)pData+((y-Y)*W+x0-X)*Bpp,(x1-x0)*Bpp);
				uLongf Capacity=compressBound(Size);u8 *pNew=(u8 *)malloc(Capacity);
				if(!pNew || compress2(pNew,&Capacity,pRaw,Size,Z_BEST_SPEED)!=Z_OK) { free(pNew);free(pRaw);return -1; }
				free(Part.m_pBacking);Part.m_pBacking=pNew;Part.m_BackingSize=Capacity;free(pRaw);
			}
			Upload(Tex,X,Y,W,H,Format,pData);return 0;
		}
		uLongf Size=(uLongf)Tex.m_Width*Tex.m_Height*Bpp;
		u8 *pRaw=Tex.m_pBacking;
		if(Tex.m_Compressed)
		{
			pRaw=(u8 *)malloc(Size);
			if(!pRaw || uncompress(pRaw,&Size,Tex.m_pBacking,Tex.m_BackingSize)!=Z_OK) { free(pRaw);return -1; }
		}
		for(int y=0;y<H;y++) mem_copy(pRaw+((Y+y)*Tex.m_Width+X)*Bpp,(const u8 *)pData+y*W*Bpp,W*Bpp);
		Upload(Tex,X,Y,W,H,Format,pData);
		if(Tex.m_Compressed)
		{
			uLongf Capacity=compressBound(Size);u8 *pNew=(u8 *)malloc(Capacity);
			if(!pNew || compress2(pNew,&Capacity,pRaw,Size,Z_BEST_SPEED)!=Z_OK) { free(pNew);free(pRaw);return -1; }
			free(Tex.m_pBacking);Tex.m_pBacking=pNew;Tex.m_BackingSize=Capacity;free(pRaw);
		}
		return 0;
	}
	CTextureHandle LoadTexture(const char *pFilename,int StorageType,int StoreFormat,int Flags) override
	{
		NativeNetworkPoll();Flush();
		char aPath[IO_MAX_PATH_LENGTH],aError[160];
		IOHANDLE File=m_pStorage->OpenFile(pFilename,IOFLAG_READ,StorageType,aPath,sizeof(aPath));
		if(!File) { TextureFailure("PNG not found",pFilename);return CTextureHandle(); }
		io_close(File);
		CTextureRead Read={};Read.m_pGraphics=this;Read.m_Slot=-1;Read.m_Flags=Flags;
		bool Success=NativeReadPng(aPath,ReadTextureRow,&Read,aError,sizeof(aError));
		for(int Col=0;Col<16;Col++) TwTextureEncoderClose(&Read.m_aEncoders[Col]);
		if(!Success)
		{
			TextureFailure(aError,pFilename);
			if(Read.m_Slot>=0) DiscardTexture(Read.m_Slot);
			return CTextureHandle();
		}
		CTexture &Tex=m_aTextures[Read.m_Slot];
		dbg_msg("3ds/texture","loaded streaming '%s' %dx%d handle=%d flags=%d",pFilename,Tex.m_Width,Tex.m_Height,Read.m_Slot,Flags);
		unsigned Empty=0,Rgb=0,BlendedBytes=0;
		for(int i=0;i<Tex.m_NumParts;i++)
		{
			CTexturePart &Part=Tex.m_pParts[i];Empty+=Part.m_Alpha.Empty();Rgb+=GpuPixelBytes(Tex,Part)==3;
			if(m_CacheReference || !Part.m_Alpha.Empty()) BlendedBytes+=NextPower(Part.m_Width)*NextPower(Part.m_Height)*GpuPixelBytes(Tex,Part);
		}
		dbg_msg("3ds/cache","'%s' pages=%d empty=%u rgb24=%u blended bytes=%u",pFilename,Tex.m_NumParts,Empty,Rgb,BlendedBytes);
		return CreateTextureHandle(Read.m_Slot);
	}
	int UnloadTexture(CTextureHandle *pHandle) override
	{
		Flush();int Id=pHandle->Id();
		if(Id>=0 && Id<MAX_TEXTURES && Id!=m_WhiteTexture && m_aTextures[Id].m_Used)
		{
			ResourceBarrier();m_aTextures[Id].m_Retired=true;
			if(m_Texture==Id) { m_Texture=-1;m_Part=0; }
		}
		pHandle->Invalidate(); return 0;
	}
	void TextureSet(CTextureHandle Handle) override { if(m_Texture!=Handle.Id()) { Flush();m_Texture=Handle.Id();m_Part=0; } }
	void QuadsBegin() override { m_Drawing=1; QuadsSetSubset(0,0,1,1); m_Rotation=0; SetColor(1,1,1,1); }
	void QuadsEnd() override { Flush(); m_Drawing=0; }
	void QuadsSetRotation(float Angle) override { m_Rotation=Angle; }
	void QuadsSetSubset(float U0,float V0,float U1,float V1,int Index=-1) override
	{ QuadsSetSubsetFree(U0,V0,U1,V0,U1,V1,U0,V1,Index); }
	void QuadsSetSubsetFree(float u0,float v0,float u1,float v1,float u2,float v2,float u3,float v3,int Index=-1) override
	{
		m_SubsetIndex=Index;
		float U[]={u0,u1,u2,u3}, V[]={v0,v1,v2,v3};
		for(int i=0;i<4;i++)
		{
			m_aU[i]=Index<0?U[i]:((Index%16)+U[i])/16.f;
			m_aV[i]=Index<0?V[i]:((Index/16)+V[i])/16.f;
		}
	}
	void QuadsDraw(CQuadItem *pItems,int Num) override
	{
		for(int i=0;i<Num;i++) { pItems[i].m_X-=pItems[i].m_Width/2; pItems[i].m_Y-=pItems[i].m_Height/2; }
		QuadsDrawTL(pItems,Num);
	}
	void QuadsDrawTL(const CQuadItem *pItems,int Num) override
	{
		static const int aCorner[]={0,1,2,3};
		for(int i=0;i<Num;i++)
		{
			const CQuadItem &Q=pItems[i];
			float X[]={Q.m_X,Q.m_X+Q.m_Width,Q.m_X+Q.m_Width,Q.m_X};
			float Y[]={Q.m_Y,Q.m_Y,Q.m_Y+Q.m_Height,Q.m_Y+Q.m_Height};
			if(m_Rotation!=0)
			{
				float Cx=Q.m_X+Q.m_Width/2,Cy=Q.m_Y+Q.m_Height/2,C=cosf(m_Rotation),S=sinf(m_Rotation);
				for(int j=0;j<4;j++) { float x=X[j]-Cx,y=Y[j]-Cy; X[j]=Cx+C*x-S*y; Y[j]=Cy+S*x+C*y; }
			}
			Emit(X,Y,aCorner);
		}
	}
	void QuadsDrawFreeform(const CFreeformItem *pItems,int Num) override
	{
		static const int aCorner[]={0,1,3,2};
		for(int i=0;i<Num;i++)
		{
			const CFreeformItem &Q=pItems[i];
			float X[]={Q.m_X0,Q.m_X1,Q.m_X3,Q.m_X2},Y[]={Q.m_Y0,Q.m_Y1,Q.m_Y3,Q.m_Y2};
			Emit(X,Y,aCorner);
		}
	}
	void SetColorVertex(const CColorVertex *pArray,int Num) override
	{ for(int i=0;i<Num;i++) if(pArray[i].m_Index>=0 && pArray[i].m_Index<4) m_aColors[pArray[i].m_Index]=Color(pArray[i].m_R,pArray[i].m_G,pArray[i].m_B,pArray[i].m_A); }
	void SetColor(float r,float g,float b,float a) override { for(int i=0;i<4;i++) m_aColors[i]=Color(r,g,b,a); }
	void SetColor4(vec4 TL,vec4 TR,vec4 BL,vec4 BR) override
	{ m_aColors[0]=Color(TL.r,TL.g,TL.b,TL.a); m_aColors[1]=Color(TR.r,TR.g,TR.b,TR.a); m_aColors[2]=Color(BR.r,BR.g,BR.b,BR.a); m_aColors[3]=Color(BL.r,BL.g,BL.b,BL.a); }
	void LinesBegin() override { m_Drawing=2; SetColor(1,1,1,1); QuadsSetSubset(0,0,1,1); }
	void LinesEnd() override { Flush(); m_Drawing=0; }
	void LinesDraw(const CLineItem *pItems,int Num) override
	{
		static const int aCorner[]={0,1,1,0};
		for(int i=0;i<Num;i++)
		{
			float dx=pItems[i].m_X1-pItems[i].m_X0,dy=pItems[i].m_Y1-pItems[i].m_Y0;
			float Len=sqrtf(dx*dx+dy*dy); if(Len==0) continue;
			float nx=-dy/Len*(m_aScreen[2]-m_aScreen[0])/800.f, ny=dx/Len*(m_aScreen[3]-m_aScreen[1])/480.f;
			float X[]={pItems[i].m_X0+nx,pItems[i].m_X1+nx,pItems[i].m_X1-nx,pItems[i].m_X0-nx};
			float Y[]={pItems[i].m_Y0+ny,pItems[i].m_Y1+ny,pItems[i].m_Y1-ny,pItems[i].m_Y0-ny};
			Emit(X,Y,aCorner);
		}
	}
	void QuadsText(float x,float y,float Size,const char *pText) override
	{
		float Start=x;
		while(*pText) { unsigned char C=*pText++; if(C=='\n') { x=Start;y+=Size; } else { QuadsSetSubset((C%16)/16.f,(C/16)/16.f,((C%16)+1)/16.f,((C/16)+1)/16.f); CQuadItem Q(x,y,Size/2,Size); QuadsDrawTL(&Q,1);x+=Size/2; } }
	}
	void Swap() override
	{
		BeginFrame();Flush();DrainCommands();BeginGpuFrame();
		if(m_RenderAhead) QueueRenderAhead();else EndSubmission();
		m_InFrame=false;m_Recording=false;
		NativeFrameSubmitted(time_get());
		int64 Now=time_get();
		if(!m_FpsTick) m_FpsTick=Now;
		m_FpsFrames++;
		if(Now-m_FpsTick>=time_freq())
		{
			s_RenderFps=m_FpsFrames*(double)time_freq()/(Now-m_FpsTick);m_FpsTick=Now;m_FpsFrames=0;
		}
		if(!m_LastStatsTick) m_LastStatsTick=Now;
		m_StatsFrames++;
		if(Now-m_LastStatsTick>time_freq()*5)
		{
			CNativeFrameStageScope Stage(NATIVE_STAGE_DIAGNOSTICS);
			dbg_msg("3ds/render","swaps/s=%.1f GPU textures=%d bytes linear free=%lu",m_StatsFrames*(double)time_freq()/(Now-m_LastStatsTick),m_Memory,(unsigned long)linearSpaceFree());
			dbg_msg("3ds/perf","draws/frame=%.1f vertices/frame=%.1f flush KiB/frame=%.1f calls/frame=%.1f uploads=%llu evictions=%llu splits=%llu CPU record=%.2fms GPU=%.2fms reuses=%llu alloc-retries=%llu decode-total=%.2fms upload-total=%.2fms cache-wait-total=%.2fms tex-binds=%llu bind-skips=%llu",
				(double)(s_Counters.m_Draws-m_LastCounters.m_Draws)/m_StatsFrames,
				(double)(s_Counters.m_Vertices-m_LastCounters.m_Vertices)/m_StatsFrames,
				(double)(s_Counters.m_DataFlushBytes-m_LastCounters.m_DataFlushBytes)/(m_StatsFrames*1024.0),
				(double)(s_Counters.m_DataFlushCalls-m_LastCounters.m_DataFlushCalls)/m_StatsFrames,
				s_Counters.m_Uploads-m_LastCounters.m_Uploads,s_Counters.m_Evictions-m_LastCounters.m_Evictions,s_Counters.m_Splits-m_LastCounters.m_Splits,
				m_RenderAhead?m_AheadCpuMs:C3D_GetProcessingTime(),m_RenderAhead?m_AheadGpuMs:C3D_GetDrawingTime(),s_Counters.m_Reuses-m_LastCounters.m_Reuses,s_Counters.m_AllocRetries-m_LastCounters.m_AllocRetries,
				(s_Counters.m_DecodeTicks-m_LastCounters.m_DecodeTicks)*1000.0/time_freq(),(s_Counters.m_UploadTicks-m_LastCounters.m_UploadTicks)*1000.0/time_freq(),(s_Counters.m_CacheWaitTicks-m_LastCounters.m_CacheWaitTicks)*1000.0/time_freq(),
				s_Counters.m_TexBinds-m_LastCounters.m_TexBinds,s_Counters.m_TexBindSkips-m_LastCounters.m_TexBindSkips);
			m_LastCounters=s_Counters;
			if(m_pTextureProfile)
			{
				for(int i=0;i<MAX_TEXTURES;i++)
				{
					const auto &Profile=m_pTextureProfile[i];const auto &Tex=m_aTextures[i];
					if(Profile.m_Draws) dbg_msg("3ds/texture-profile","handle=%d size=%dx%d parts=%d array=%d frames=%d draws=%u vertices=%u candidates=%u grouped-quads=%u",
						i,Tex.m_Width,Tex.m_Height,Tex.m_NumParts,Tex.m_ArrayTiles,m_StatsFrames,Profile.m_Draws,Profile.m_Vertices,Profile.m_ClippedCandidates,Profile.m_GroupedQuads);
				}
				mem_zero(m_pTextureProfile,MAX_TEXTURES*sizeof(CTextureProfile));
			}
			dbg_msg("3ds/cache","skipped alpha-zero primitives=%llu RGB24 uploads=%llu resident bytes=%d",s_Counters.m_EmptySkips,s_Counters.m_RgbUploads,m_Memory);
			dbg_msg("3ds/pipeline","deferred=%d prepared-before-gpu=%llu replays=%llu command-drains=%llu vertex-drains=%llu mutation-fences=%llu",
				m_Deferred,m_DeferredVertices,m_Replays,m_CommandDrains,m_VertexDrains,m_MutationFences);
			dbg_msg("3ds/schedule","latch-ready=%llu latch-waits=%llu latch-wakeups=%llu",m_PresentSkips,m_PresentWaits,m_PresentWakeups);
			dbg_msg("3ds/present","renders=%llu presents=%llu pending=%d GPU-timing=%s",m_AheadRenders,m_AheadPresents,m_PresentPending,m_RenderAhead?"completed-render-only":"combined-queue");
			m_StatsFrames=0;m_LastStatsTick=Now;
		}
	}
	void InsertSignal(semaphore *pSemaphore) override { WaitForIdle(); pSemaphore->signal(); }
	bool IsIdle() const override { return true; } // No background CPU command worker.
	void WaitForIdle() override
	{
		Flush();DrainCommands();if(m_InFrame) EndSubmission();m_InFrame=false;m_Recording=false;
		CompletePendingPresent();
		C3D_FrameBegin(0); EndSubmission();
		C3D_FrameBegin(0); EndSubmission();
	}
	void ReadBackbuffer(unsigned char **ppPixels,int x,int y,int w,int h) override { *ppPixels=NULL; dbg_msg("3ds/gfx","backbuffer capture not implemented"); }
	void TakeScreenshot(const char *) override { dbg_msg("3ds/gfx","screenshots not implemented"); }
	int GetVideoModes(CVideoMode *pModes,int MaxModes,int Screen) override
	{ if(MaxModes<=0 || Screen!=0) return 0; pModes[0].m_Width=400;pModes[0].m_Height=240;pModes[0].m_Red=pModes[0].m_Green=pModes[0].m_Blue=8;return 1; }
	int GetNumScreens() const override { return 1; }
	bool Fullscreen(bool State) override { return State; }
	void SetWindowBordered(bool) override {}
	bool SetWindowScreen(int Index) override { return Index==0; }
	bool SetVSync(bool State) override { return State; }
	int GetWindowScreen() override { return 0; }
	void Minimize() override {}
	void Maximize() override {}
	int WindowActive() override { return 1; }
	int WindowOpen() override { return 1; }
};
}

static CGraphics3DS *s_pNativeGraphics;
void NativeGetRenderCounters(CNativeRenderCounters *pCounters) { *pCounters=s_Counters; }
float NativeRenderFps() { return s_RenderFps; }
bool NativeTextureDiagnostics()
{
	if(!s_pNativeGraphics) return false;
	FILE *p=fopen("cache-recycle-test","rb");
	if(p) { fclose(p);s_pNativeGraphics->CacheRecycleDiagnostics();return true; }
	return s_pNativeGraphics->RunTextureDiagnostics();
}
void NativeDumpAlphaDiagnostics() { if(s_pNativeGraphics) s_pNativeGraphics->DumpAlphaDiagnostics(); }
IEngineGraphics *CreateEngineGraphicsThreaded() { s_pNativeGraphics=new CGraphics3DS;return s_pNativeGraphics; }
IGraphics::CTextureHandle NativeLoadMapTexture(IGraphics *pGraphics,IMap *pMap,int Data,int W,int H,int Format,int Flags)
{ return s_pNativeGraphics && pGraphics==s_pNativeGraphics?s_pNativeGraphics->LoadMapTexture(pMap,Data,W,H,Format,Flags):IGraphics::CTextureHandle(); }
void NativeCollectMapTextures(IGraphics *pGraphics) { if(s_pNativeGraphics && pGraphics==s_pNativeGraphics) s_pNativeGraphics->CollectMapTextures(); }
bool NativeGraphicsPerfReference() { return s_pNativeGraphics && s_pNativeGraphics->PerfReference(); }
